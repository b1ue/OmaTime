#!/usr/bin/env python3
"""OmaTime 0.3.5: read-only, cached loopback telemetry for Omalauncher."""
import argparse
from collections import deque
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import json
import math
import os
from pathlib import Path
import re
import shutil
import subprocess
import threading
import time

HOME = Path.home()
THEME = HOME / ".local/state/omarchy/current/theme.name"
PORT = 17421
PROC = Path("/proc")
CPU_INTERVAL, CPU_WINDOW, CPU_TTL = 5.0, 15.0, 30.0
ACTIVE_FOR = 75.0
SLOW_INTERVAL = 15.0
FAST_FOR = 25.0
HISTORY_GAP = 35.0
TTLS = {"cpu": CPU_TTL, "battery": 150, "ram": 90, "disk": 180}
HELPER_VERSION = "2.0.0"


def theme():
    try:
        value = THEME.read_text(encoding="utf-8").strip().splitlines()[0]
        if re.fullmatch(r"[\w .-]{1,64}", value):
            return value
    except (OSError, ValueError, IndexError):
        pass
    return ""


def launcher_command():
    return shutil.which("omalauncher") or shutil.which("phone")


def battery():
    command = launcher_command()
    if not command:
        return None
    try:
        v = json.loads(subprocess.check_output(
            [command, "battery"], stderr=subprocess.DEVNULL, timeout=2))
        n = v.get("level")
        if type(n) in (float, int) and 0 <= n <= 100:
            return round(n)
    except (OSError, subprocess.SubprocessError, ValueError, AttributeError):
        pass
    return None


def ram():
    try:
        mem = {}
        for row in (PROC / "meminfo").read_text().splitlines():
            if row.startswith(("MemAvailable:", "MemTotal:", "MemFree:", "Buffers:", "Cached:")):
                mem[row.split(":")[0]] = int(row.split()[1])
        # Same available-memory definition as modern free/btop, not RSS or cache alone.
        total = mem["MemTotal"]
        avail = mem.get("MemAvailable")
        if avail is None:
            return None
        if total > 0 and 0 <= avail <= total:
            return round(100 * (total - avail) / total)
    except (OSError, ValueError, KeyError, IndexError, ZeroDivisionError):
        pass
    return None


def disk():
    try:
        d = shutil.disk_usage(HOME)
        if d.total > 0:
            return round(100 * d.used / d.total)
    except (OSError, ZeroDivisionError):
        pass
    return None


def cpu_stat(proc=PROC):
    # Ignore guest/guest_nice, already counted in user/nice.
    with (proc / "stat").open(encoding="ascii") as src:
        fields = src.readline().split()
    if len(fields) < 9 or fields[0] != "cpu":
        raise ValueError("missing aggregate CPU counters")
    values = tuple(map(int, fields[1:9]))
    if min(values) < 0:
        raise ValueError("negative counter")
    return values


def process_ticks(proc=PROC):
    """A PID/start-time keyed snapshot. Never expose process names or IDs."""
    result = {}
    for path in proc.iterdir():
        if not path.name.isdigit():
            continue
        try:
            content = (path / "stat").read_text(encoding="ascii")
            # comm can contain spaces and parentheses; fields after its last ')' are stable.
            fields = content[content.rindex(")") + 1:].split()
            start = int(fields[19])    # /proc/PID/stat field 22
            ticks = int(fields[11]) + int(fields[12])  # fields 14, 15
            if start >= 0 and ticks >= 0:
                result[(int(path.name), start)] = ticks
        except (OSError, UnicodeError, ValueError, IndexError):
            continue
    if not result:
        raise ValueError("no readable process counters")
    return result


def cores_available():
    try:
        return max(1, len(os.sched_getaffinity(0)))
    except (AttributeError, OSError):
        return max(1, os.cpu_count() or 1)


def cpu_delta(source, a, b, elapsed, cores, hz):
    if elapsed <= 0:
        return None
    if source == "stat":
        ds = [y - x for x, y in zip(a, b)]
        if len(ds) != 8 or min(ds) < 0 or sum(ds) <= 0:
            return None
        return 100 * (sum(ds) - ds[3] - ds[4]) / sum(ds)
    # Same surviving-process approach as Omalauncher's Control face, but
    # use the measured monotonic interval, actual CLK_TCK and PID starttime.
    deltas = [v - a[k] for k, v in b.items() if k in a and v >= a[k]]
    if not deltas or cores < 1 or hz <= 0:
        return None
    return min(100.0, 100 * sum(deltas) / (elapsed * hz * cores))


class CpuMeter:
    def __init__(self, source="auto", proc=PROC, launcher=None, clock=time.monotonic):
        self.mode = source
        self.launcher = bool(launcher_command()) if launcher is None else launcher
        self.preferred = "process" if self.launcher else "stat"
        self.source = self.preferred if source == "auto" else source
        self.proc, self.clock = proc, clock
        self.hz = os.sysconf("SC_CLK_TCK")
        self.cores = cores_available()
        self.history = deque(maxlen=10)
        self.last_valid = None
        self.state = "warming"
        self.failures = 0

    def reset(self):
        self.history.clear()
        self.state = "warming"

    def fail(self, state):
        self.state = state
        self.failures += 1
        if self.mode == "auto" and self.failures >= 3:
            # Fall back only if the selected method is unusable, never mix deltas.
            self.source = "stat" if self.source == "process" else "process"
            self.history.clear()
            self.last_valid = None
            self.failures = 0
            self.state = "warming"

    def observe(self, snapshot, at, cores=None):
        if cores is None:
            cores = self.cores
        if cores != self.cores:
            self.cores = cores
            self.reset()
        if self.history and (at <= self.history[-1][0] or at - self.history[-1][0] > HISTORY_GAP):
            self.reset()
        if self.history and self.source == "stat":
            previous = self.history[-1][1]
            if any(b < a for a, b in zip(previous, snapshot)):
                # Synthetic counters may shrink when a process exits.
                self.reset()
                self.fail("counter_reset")
                if self.source != "stat":
                    return
            elif snapshot == previous:
                # A frozen shim counter is not idle CPU or a new sample.
                self.fail("counter_unchanged")
                return
        if not self.history:
            self.history.append((at, snapshot))
            self.state = "warming"
            return
        while len(self.history) > 1 and at - self.history[0][0] > CPU_WINDOW + CPU_INTERVAL:
            self.history.popleft()
        # Prefer a baseline around 15 seconds ago, or the earliest warm-up sample.
        past_at, past = min(self.history, key=lambda entry: abs(at - entry[0] - CPU_WINDOW))
        self.history.append((at, snapshot))
        span = at - past_at
        if span < 2:
            return
        value = cpu_delta(self.source, past, snapshot, span, cores, self.hz)
        if value is None or not math.isfinite(value):
            self.fail("invalid_delta")
            return
        self.last_valid = (round(value), at, round(span, 1))
        self.state = "ok"
        self.failures = 0

    def sample(self):
        try:
            before = self.clock()
            source = self.source
            snapshot = process_ticks(self.proc) if source == "process" else cpu_stat(self.proc)
            after = self.clock()
            self.observe(snapshot, (before + after) / 2, cores_available())
        except (OSError, ValueError):
            self.reset()
            self.fail("unavailable")

    def report(self, now):
        age = None
        value = None
        window = None
        if self.last_valid:
            v, at, span = self.last_valid
            age = max(0, round(now - at, 1))
            if age < CPU_TTL:
                value, window = v, span
        return {"cpu": value, "cpu_age_s": age, "cpu_window_s": window,
                "cpu_source": "visible-process" if self.source == "process" else "proc-stat",
                "cpu_status": self.state if value is not None or self.state != "ok" else "stale",
                "cpu_cores": self.cores}


class Sampler:
    """The request handler never sleeps, shells out, or scans /proc."""
    def __init__(self, source="auto"):
        self.meter = CpuMeter(source)
        self.lock = threading.Lock()
        self.wake = threading.Event()
        self.stop_event = threading.Event()
        self.last_request = time.monotonic()
        self.fast_until = self.last_request + FAST_FOR
        self.cache = {}
        self.cpu_report = self.meter.report(self.last_request)
        self.cpu_report_at = self.last_request
        self.next_due = {"battery": 0, "ram": 0, "disk": 0}
        self.thread = threading.Thread(target=self.run, daemon=True, name="omatime-sampler")

    def start(self):
        self.thread.start()

    def stop(self):
        self.stop_event.set()
        self.wake.set()
        self.thread.join(timeout=4)

    def run(self):
        while not self.stop_event.is_set():
            now = time.monotonic()
            with self.lock:
                active = now - self.last_request <= ACTIVE_FOR
            if not active:
                self.meter.reset()
                self.wake.wait(30)
                self.wake.clear()
                continue
            self.meter.sample()
            now = time.monotonic()
            with self.lock:
                self.cpu_report = self.meter.report(now)
                self.cpu_report_at = now
            # Slow or unavailable launcher battery commands cannot block HTTP.
            for name, read, period in (("ram", ram, 10), ("disk", disk, 30), ("battery", battery, 30)):
                if now >= self.next_due[name]:
                    self.next_due[name] = now + period
                    value = read()
                    if value is not None:
                        with self.lock:
                            self.cache[name] = (value, time.monotonic())
            with self.lock:
                interval = CPU_INTERVAL if time.monotonic() < self.fast_until else SLOW_INTERVAL
            delay = max(0.05, interval - (time.monotonic() - now))
            self.wake.wait(delay)
            self.wake.clear()

    def response(self):
        now = time.monotonic()
        with self.lock:
            gap = now - self.last_request
            was_idle = gap > ACTIVE_FOR
            was_fast = now < self.fast_until
            if gap <= FAST_FOR or was_idle:
                self.fast_until = now + FAST_FOR
            self.last_request = now
            faster = not was_fast and now < self.fast_until
            result = dict(self.cpu_report)
            age = result["cpu_age_s"]
            if age is not None:
                age += max(0, now - self.cpu_report_at)
                result["cpu_age_s"] = round(age, 1)
                if age >= CPU_TTL:
                    result.update(cpu=None, cpu_status="stale", cpu_window_s=None)
            elif was_idle:
                result["cpu_status"] = "warming"
            for name in ("battery", "ram", "disk"):
                entry = self.cache.get(name)
                age = max(0, now - entry[1]) if entry else None
                result[name] = entry[0] if age is not None and age < TTLS[name] else None
                result[name + "_age_s"] = round(age, 1) if age is not None else None
        if was_idle or faster:
            self.wake.set()
        result.update(version=1, helper_version=HELPER_VERSION, theme=theme())
        return result


class Feed(BaseHTTPRequestHandler):
    def do_GET(self):
        if (self.headers.get("Host") != f"127.0.0.1:{PORT}" or
                self.path != "/omatime/v1"):
            self.send_error(404)
            return
        raw = json.dumps(self.server.sampler.response(), allow_nan=False).encode("utf-8")
        self.send_response(200)
        self.send_header("Content-Type", "application/json")
        self.send_header("Content-Length", str(len(raw)))
        self.send_header("Cache-Control", "no-store")
        self.end_headers()
        try:
            self.wfile.write(raw)
        except (BrokenPipeError, ConnectionResetError):
            pass

    def log_message(self, *args):
        pass


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--cpu-source", choices=("auto", "process", "stat"), default="auto",
                        help="auto prefers visible processes in Omalauncher; stat on ordinary Linux")
    parser.add_argument("--diagnose", action="store_true", help="print a sample after warm-up without opening a server")
    args = parser.parse_args()
    sampler = Sampler(args.cpu_source)
    if args.diagnose:
        sampler.start()
        try:
            time.sleep(2 * CPU_INTERVAL + 1)
            print(json.dumps(sampler.response(), indent=2))
        finally:
            sampler.stop()
        return
    with ThreadingHTTPServer(("127.0.0.1", PORT), Feed) as server:
        server.daemon_threads = True
        server.sampler = sampler
        print(f"OmaTime helper {HELPER_VERSION} • theme {theme() or '(not found)'}", flush=True)
        print(f"CPU: {sampler.meter.source} • {CPU_WINDOW:g}s window after warm-up • loopback only", flush=True)
        print("Leave this session running. Ctrl+C stops sync.", flush=True)
        sampler.start()
        try:
            server.serve_forever()
        except KeyboardInterrupt:
            pass
        finally:
            sampler.stop()


if __name__ == "__main__":
    main()
