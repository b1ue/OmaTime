#!/usr/bin/env python3
"""Safe start/stop/restart/status controller for the OmaTime loopback bridge."""
from contextlib import closing
from http.client import HTTPConnection, HTTPException
import json
import os
from pathlib import Path
import signal
import subprocess
import sys
import time

HOME = Path.home()
BRIDGE_SCRIPT = Path(__file__).resolve().parent / "omatime.py"
CACHE_DIR = HOME / ".cache/omatime"
PID_FILE = CACHE_DIR / "bridge.pid"
LOG_FILE = Path("/tmp/omatime-bridge.log")
PORT = 17421
MAX_LOG_BYTES = 256 * 1024


def probe_bridge(timeout=1.0, include_status=False):
    endpoint = "/omatime/v1/ready"
    headers = {}
    try:
        if include_status:
            token = (CACHE_DIR / "bridge.token").read_text(encoding="ascii").strip()
            headers["Authorization"] = f"Bearer {token}"
            endpoint = "/omatime/v1/status"
        with closing(HTTPConnection("127.0.0.1", PORT, timeout=timeout)) as connection:
            connection.request("GET", endpoint, headers=headers)
            response = connection.getresponse()
            if response.status == 200:
                return json.loads(response.read(16384))
    except (OSError, ValueError, HTTPException):
        pass
    return None


def _cmdline_for_pid(pid):
    try:
        raw = Path(f"/proc/{pid}/cmdline").read_bytes()
        return [p.decode("utf-8", errors="ignore") for p in raw.split(b"\x00") if p]
    except OSError:
        return []


def _is_bridge_pid(pid):
    if pid <= 1 or pid == os.getpid() or pid == os.getppid():
        return False
    args = _cmdline_for_pid(pid)
    if not args:
        return False
    prog = os.path.basename(args[0]).lower()
    if "python" not in prog:
        return False
    return any(os.path.basename(a) == "omatime.py" for a in args[1:])


def find_bridge_pids():
    pids = set()
    try:
        saved = int(PID_FILE.read_text(encoding="utf-8").strip())
        if _is_bridge_pid(saved):
            pids.add(saved)
    except (OSError, ValueError):
        pass
    try:
        for entry in Path("/proc").iterdir():
            if entry.name.isdigit():
                pid = int(entry.name)
                if _is_bridge_pid(pid):
                    pids.add(pid)
    except OSError:
        pass
    return sorted(pids)


def _pid_alive(pid):
    try:
        os.kill(pid, 0)
        return True
    except OSError:
        return False


def stop_bridge(quiet=False):
    pids = find_bridge_pids()
    if not pids:
        try:
            PID_FILE.unlink()
        except OSError:
            pass
        if not quiet:
            print("Bridge was not running")
        return 0

    for pid in pids:
        try:
            os.kill(pid, signal.SIGTERM)
        except OSError:
            pass

    deadline = time.monotonic() + 2.5
    while time.monotonic() < deadline:
        alive = [p for p in pids if _pid_alive(p)]
        if not alive:
            break
        time.sleep(0.1)

    for pid in pids:
        if _pid_alive(pid):
            try:
                os.kill(pid, signal.SIGKILL)
            except OSError:
                pass

    try:
        PID_FILE.unlink()
    except OSError:
        pass

    # Wait briefly for loopback port to release
    deadline = time.monotonic() + 1.0
    while time.monotonic() < deadline and probe_bridge(timeout=0.2) is not None:
        time.sleep(0.1)

    if not quiet:
        print("Stopped OmaTime bridge")
    return 0


def start_bridge():
    existing = probe_bridge(timeout=0.8)
    if existing is not None:
        pids = find_bridge_pids()
        suffix = f" (PID {pids[0]})" if pids else ""
        print(f"OmaTime bridge running{suffix}")
        return 0

    # Clean up any wedged bridge process that isn't answering HTTP
    if find_bridge_pids():
        stop_bridge(quiet=True)

    CACHE_DIR.mkdir(parents=True, exist_ok=True)
    mode = "ab"
    try:
        if LOG_FILE.exists() and LOG_FILE.stat().st_size > MAX_LOG_BYTES:
            mode = "wb"
    except OSError:
        pass

    with LOG_FILE.open(mode) as log:
        stamp = time.strftime("%Y-%m-%d %H:%M:%S")
        log.write(f"\n--- [{stamp}] starting OmaTime bridge ---\n".encode("utf-8"))
        log.flush()
        proc = subprocess.Popen(
            [sys.executable, str(BRIDGE_SCRIPT)],
            stdin=subprocess.DEVNULL,
            stdout=log,
            stderr=subprocess.STDOUT,
            start_new_session=True,
            close_fds=True,
        )

    try:
        PID_FILE.write_text(f"{proc.pid}\n", encoding="utf-8")
    except OSError:
        pass

    deadline = time.monotonic() + 4.5
    while time.monotonic() < deadline:
        if probe_bridge(timeout=0.4) is not None:
            print(f"Started OmaTime bridge (PID {proc.pid})")
            return 0
        if proc.poll() is not None:
            break
        time.sleep(0.15)

    tail = ""
    try:
        lines = [ln.strip() for ln in LOG_FILE.read_text(encoding="utf-8", errors="ignore").splitlines() if ln.strip()]
        if lines:
            tail = f": {lines[-1][:80]}"
    except OSError:
        pass
    print(f"Bridge failed to start{tail}")
    return 1


def status_bridge():
    data = probe_bridge(include_status=True) or probe_bridge()
    pids = find_bridge_pids()
    if data is not None:
        age = data.get("last_poll_age_s")
        link = f"linked ({round(age)}s ago)" if isinstance(age, (int, float)) and age < 180 else "waiting for watch"
        pid_txt = f"PID {pids[0]}" if pids else "external"
        print(f"Running ({pid_txt}) · {link}")
        return 0
    print("Stopped")
    return 1


def main():
    action = sys.argv[1] if len(sys.argv) > 1 else "status"
    if action == "start":
        return start_bridge()
    if action == "stop":
        return stop_bridge()
    if action == "restart":
        stop_bridge(quiet=True)
        return start_bridge()
    if action == "status":
        return status_bridge()
    print(f"Usage: {Path(sys.argv[0]).name} start|stop|restart|status", file=sys.stderr)
    return 2


if __name__ == "__main__":
    raise SystemExit(main())
