#!/usr/bin/env python3
"""OmaTime 0.4.2: authenticated loopback telemetry and Omalauncher bridge."""
import argparse
from collections import deque
from datetime import datetime
from hmac import compare_digest
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import json
import math
import os
from pathlib import Path
import re
import secrets
import shutil
import subprocess
import tempfile
import threading
import time

HOME = Path.home()
THEME_DIR = HOME / ".local/state/omarchy/current/theme"
THEME = HOME / ".local/state/omarchy/current/theme.name"
THEMES_ROOT = HOME / ".config/omarchy/themes"
CACHE_DIR = HOME / ".cache/omatime"
ANDROID_CACHE = CACHE_DIR / "android.json"
NOTE_FILE = CACHE_DIR / "note.txt"
CUSTOM_SLOT_FILE = CACHE_DIR / "custom.json"
WATCH_CACHE = CACHE_DIR / "watch.json"
PAIRING_FILE = CACHE_DIR / "bridge.token"

PORT = 17421
PROC = Path("/proc")
CPU_INTERVAL, CPU_WINDOW, CPU_TTL = 5.0, 15.0, 30.0
ACTIVE_FOR = 75.0
SLOW_INTERVAL = 15.0
FAST_FOR = 25.0
HISTORY_GAP = 35.0
TTLS = {
    "cpu": CPU_TTL,
    "battery": 150,
    "ram": 90,
    "disk": 180,
    "calendar": 300,
    "location": 600,
    "environment": 180,
    "airpods": 120,
    "agents": 60,
    "steps": 150,
    "android": 85,
}
WATCH_TTLS = {"battery": 180, "charging": 180, "page": 180, "steps": 180, "bpm": 120}
HEALTH_FIELDS = ("steps", "bpm")
HELPER_VERSION = "3.3.0"
WIDGET_MANAGED = os.environ.get("OMATIME_WIDGET_BRIDGE") == "1"

PAGE_NAMES = (
    "Ridgeline", "Shell", "Topo", "Scout", "System", "Health", "Complications"
)
AGENT_PROCS = {
    "codex": "CODEX",
    "claude": "CLAUDE",
    "agy": "AGY",
    "hermes": "HERMES",
    "opencode": "OPENCODE",
    "grok": "GROK",
}
HEX_RE = re.compile(r'^\s*([A-Za-z0-9_]+)\s*=\s*["\']?(#[0-9A-Fa-f]{6})["\']?')
MODE_RE = re.compile(r'^\s*mode\s*=\s*["\']?(light|dark)["\']?', re.IGNORECASE)


def theme():
    try:
        value = THEME.read_text(encoding="utf-8").strip().splitlines()[0]
        if re.fullmatch(r"[\w .-]{1,64}", value):
            return value
    except (OSError, ValueError, IndexError):
        pass
    return ""


def parse_hex_rgb(text):
    if not isinstance(text, str) or len(text) != 7 or not text.startswith("#"):
        return None
    try:
        return (int(text[1:3], 16), int(text[3:5], 16), int(text[5:7], 16))
    except ValueError:
        return None


def rgb_to_pebble64(rgb):
    r, g, b = rgb
    r2 = min(3, max(0, (r * 3 + 127) // 255))
    g2 = min(3, max(0, (g * 3 + 127) // 255))
    b2 = min(3, max(0, (b * 3 + 127) // 255))
    return 0xC0 | (r2 << 4) | (g2 << 2) | b2


def pebble64_to_hex(byte):
    r = ((byte >> 4) & 3) * 85
    g = ((byte >> 2) & 3) * 85
    b = (byte & 3) * 85
    return f"#{r:02x}{g:02x}{b:02x}"


def luminance(rgb):
    return 0.299 * rgb[0] + 0.587 * rgb[1] + 0.114 * rgb[2]


def step_toward(byte, target):
    """Move a 64-color Pebble byte one channel step toward target so layers stay distinct."""
    out = 0xC0
    for shift in (4, 2, 0):
        a = (byte >> shift) & 3
        b = (target >> shift) & 3
        if a < b:
            a += 1
        elif a > b:
            a -= 1
        out |= a << shift
    return out


def parse_colors_toml(text):
    colors = {}
    mode = None
    for line in text.splitlines():
        m = MODE_RE.match(line)
        if m:
            mode = m.group(1).lower()
            continue
        c = HEX_RE.match(line)
        if c:
            rgb = parse_hex_rgb(c.group(2))
            if rgb is not None:
                colors[c.group(1).lower()] = rgb
    return mode, colors


def palette_from_colors(mode, colors):
    """Build OmaTime's 10-byte Pebble 64-color palette [bg, fg, accent, alt, sun, sea, ridge, shade, ink, ok]."""
    if not colors:
        return None

    def pick(*keys, default=None):
        for k in keys:
            if k in colors:
                return colors[k]
        return default

    bg_rgb = pick("background", "color0", "dark_background", default=(0, 0, 0))
    is_light = (mode == "light") or (mode != "dark" and luminance(bg_rgb) > 140)
    fg_default = (40, 40, 40) if is_light else (190, 190, 200)
    ink_default = (0, 0, 0) if is_light else (255, 255, 255)

    fg_rgb = pick("foreground", "color7", "light_foreground", default=fg_default)
    ink_rgb = pick("bright_foreground", "color15", "cursor", "foreground", default=ink_default)
    accent_rgb = pick("accent", "active_border_color", "bright_blue", "blue", "color4", default=ink_rgb)
    alt_rgb = pick("magenta", "bright_magenta", "red", "bright_red", "color5", "color1", default=accent_rgb)
    sun_rgb = pick("yellow", "bright_yellow", "orange", "color3", "color11", default=accent_rgb)
    sea_rgb = pick("cyan", "bright_cyan", "blue", "color6", "color14", "color4", default=accent_rgb)
    ridge_rgb = pick("muted", "dark_foreground", "color8", "selection", default=fg_rgb)
    shade_rgb = pick("selection", "selection_background", "lighter_background", "dark_background", default=bg_rgb)
    ok_rgb = pick("green", "bright_green", "color2", "color10", "accent", default=accent_rgb)

    bg = rgb_to_pebble64(bg_rgb)
    ink = rgb_to_pebble64(ink_rgb)
    fg = rgb_to_pebble64(fg_rgb)
    accent = rgb_to_pebble64(accent_rgb)
    alt = rgb_to_pebble64(alt_rgb)
    sun = rgb_to_pebble64(sun_rgb)
    sea = rgb_to_pebble64(sea_rgb)
    ridge = rgb_to_pebble64(ridge_rgb)
    shade = rgb_to_pebble64(shade_rgb)
    ok = rgb_to_pebble64(ok_rgb)

    opposite = 0xC0 if is_light else 0xFF
    if ink == bg:
        ink = opposite
    if fg == bg:
        fg = step_toward(bg, ink)
    if accent == bg:
        accent = ink
    if alt == bg:
        alt = accent
    if sun == bg:
        sun = accent
    if sea == bg:
        sea = fg
    if ok == bg:
        ok = accent
    if ridge == bg:
        ridge = step_toward(bg, fg)
    if shade == ridge:
        shade = step_toward(ridge, bg)
    if shade == bg and ridge != bg:
        shade = step_toward(bg, ridge)

    return [bg, fg, accent, alt, sun, sea, ridge, shade, ink, ok]


def palette_for_current_theme(theme_name=None):
    candidates = [THEME_DIR / "colors.toml"]
    name = theme_name if theme_name is not None else theme()
    if name:
        slug = re.sub(r"[^a-zA-Z0-9._-]+", "-", name).strip("-")
        if slug:
            candidates.append(THEMES_ROOT / slug / "colors.toml")
    for path in candidates:
        try:
            text = path.read_text(encoding="utf-8")
            mode, colors = parse_colors_toml(text)
            pal = palette_from_colors(mode, colors)
            if pal:
                return pal
        except OSError:
            continue
    return None


def launcher_command():
    return shutil.which("omalauncher") or shutil.which("phone")


def run_launcher_json(args, timeout=2.0):
    command = launcher_command()
    if not command:
        return None
    try:
        out = subprocess.check_output(
            [command, *args], stderr=subprocess.DEVNULL, timeout=timeout
        )
        return json.loads(out)
    except (OSError, subprocess.SubprocessError, ValueError):
        return None


def battery_info():
    v = run_launcher_json(["battery"], timeout=2.0)
    if not isinstance(v, dict):
        return None
    n = v.get("level")
    if type(n) not in (float, int) or not (0 <= n <= 100):
        return None
    temp = v.get("temp")
    return {
        "level": round(n),
        "charging": bool(v.get("charging")),
        "saver": bool(v.get("saver")),
        "temp": round(float(temp), 1) if isinstance(temp, (int, float)) and math.isfinite(temp) else None,
        "status": str(v.get("status") or ""),
        **{k: v.get(k) for k in ("voltage", "cycles", "health", "plugged")},
    }


def battery():
    info = battery_info()
    return info["level"] if info else None


def calendar_next():
    events = run_launcher_json(["calendar", "2"], timeout=2.5)
    if not isinstance(events, list):
        return None
    now = time.time()
    timed = []
    all_day = []
    for ev in events:
        if not isinstance(ev, dict):
            continue
        title = str(ev.get("title") or "").strip()
        start = ev.get("start")
        end = ev.get("end")
        if not title or not isinstance(start, (int, float)):
            continue
        if isinstance(end, (int, float)) and end <= now:
            continue
        if ev.get("allDay"):
            all_day.append((start, title))
        else:
            timed.append((start, end or start + 3600, title))
    today = datetime.fromtimestamp(now).date()
    later_today = sum(now < start and datetime.fromtimestamp(start).date() == today
                      for start, _, _ in timed)
    next_start = min((start for start, _, _ in timed if start > now), default=None)
    stats = {"start": next_start, "today": later_today}
    timed.sort(key=lambda x: x[0])
    if timed:
        start, end, title = timed[0]
        dt = datetime.fromtimestamp(start)
        now_dt = datetime.fromtimestamp(now)
        if start <= now < end:
            return {"label": "NOW", "value": title, **stats}
        if dt.date() == now_dt.date():
            prefix = dt.strftime("%H:%M ")
        else:
            prefix = dt.strftime("%a %H:%M ")
        return {"label": "NEXT", "value": prefix + title, **stats}
    all_day.sort(key=lambda x: x[0])
    if all_day:
        start, title = all_day[0]
        dt = datetime.fromtimestamp(start)
        now_dt = datetime.fromtimestamp(now)
        label = "TODAY" if dt.date() == now_dt.date() else dt.strftime("%a").upper()
        return {"label": label, "value": title, **stats}
    return {"label": "NEXT", "value": "FREE", **stats}


def environment_info():
    v = run_launcher_json(["environment"], timeout=2.0)
    if not isinstance(v, dict):
        return None
    return {
        k: round(float(v[k]), 1)
        for k in ("pressure", "altitude", "light", "temp", "humidity")
        if isinstance(v.get(k), (int, float)) and math.isfinite(v[k])
    }


def steps_info():
    v = run_launcher_json(["steps"], timeout=2.0)
    return v if isinstance(v, dict) else None


def location_info():
    v = run_launcher_json(["location"], timeout=2.5)
    if not isinstance(v, dict):
        return None
    lat, lon = v.get("lat"), v.get("lon")
    if (
        isinstance(lat, (int, float)) and isinstance(lon, (int, float))
        and math.isfinite(lat) and math.isfinite(lon)
        and abs(lat) <= 90 and abs(lon) <= 180
    ):
        stamp = v.get("time")
        now = time.time()
        return {
            "lat": round(float(lat), 4),
            "lon": round(float(lon), 4),
            "time": int(stamp) if type(stamp) in (int, float) and 0 < stamp <= now + 30 else int(now),
        }
    return None


def airpods_info():
    v = run_launcher_json(["airpods"], timeout=1.5)
    if not isinstance(v, dict) or not v.get("connected"):
        return None
    parts = []
    left = v.get("left") or {}
    right = v.get("right") or {}
    headset = fields(v.get("headset"))
    if isinstance(headset.get("level"), (int, float)):
        parts.append(f"{round(headset['level'])}%")
    else:
        l_lvl = left.get("level") if isinstance(left, dict) else None
        r_lvl = right.get("level") if isinstance(right, dict) else None
        if isinstance(l_lvl, (int, float)) and isinstance(r_lvl, (int, float)):
            parts.append(f"{round(l_lvl)}/{round(r_lvl)}")
        elif isinstance(l_lvl, (int, float)):
            parts.append(f"L{round(l_lvl)}")
        elif isinstance(r_lvl, (int, float)):
            parts.append(f"R{round(r_lvl)}")
    mode = str(v.get("mode") or "").lower()
    mode_map = {"anc": "ANC", "transparency": "TRN", "adaptive": "ADP", "off": "OFF"}
    if mode in mode_map:
        parts.append(mode_map[mode])
    levels = {}
    for key in ("left", "right", "case", "headset"):
        part = v.get(key)
        if isinstance(part, dict):
            levels[key] = part.get("level")
    return {"label": "PODS", "value": " ".join(parts), "mode": mode, **levels}


def active_agents(proc=PROC):
    """Return aggregate list of active known coding agents (names only, never paths/args)."""
    found = set()
    try:
        for path in proc.iterdir():
            if not path.name.isdigit():
                continue
            try:
                comm = (path / "comm").read_text(encoding="ascii", errors="ignore").strip().lower()
                if comm in AGENT_PROCS:
                    found.add(AGENT_PROCS[comm])
                    continue
                if comm in ("node", "python", "python3", "main"):
                    raw = (path / "cmdline").read_bytes()[:256]
                    argv0 = raw.split(b"\x00")[:2]
                    for part in argv0:
                        base = os.path.basename(part.decode("ascii", errors="ignore")).lower()
                        if base in AGENT_PROCS:
                            found.add(AGENT_PROCS[base])
            except OSError:
                continue
    except OSError:
        pass
    return sorted(found)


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


def sanitize_note(text):
    if not isinstance(text, str):
        return ""
    cleaned = re.sub(r"[^A-Z0-9 :%@>*./-]", " ", text.upper())
    cleaned = re.sub(r"\s+", " ", cleaned).strip()
    return cleaned[:32]


def read_json_if_fresh(path, max_age=300):
    try:
        st = path.stat()
        age = max(0.0, time.time() - st.st_mtime)
        if max_age is not None and age > max_age:
            return None, age
        data = json.loads(path.read_text(encoding="utf-8"))
        if isinstance(data, dict):
            return data, age
    except (OSError, ValueError):
        pass
    return None, None


def read_note_file(path=NOTE_FILE):
    try:
        text = path.read_text(encoding="utf-8").strip().splitlines()
        if not text:
            return ""
        return sanitize_note(text[0])
    except OSError:
        return ""


def atomic_write_json(path, payload):
    try:
        path.parent.mkdir(parents=True, exist_ok=True)
        tmp = path.with_suffix(path.suffix + ".tmp")
        tmp.write_text(json.dumps(payload, separators=(",", ":")), encoding="utf-8")
        os.replace(tmp, path)
    except OSError:
        pass


def pairing_token():
    try:
        existing = PAIRING_FILE.read_text(encoding="ascii").strip()
    except (FileNotFoundError, UnicodeError):
        existing = ""
    if re.fullmatch(r"[A-Za-z0-9_-]{32}", existing):
        PAIRING_FILE.chmod(0o600)
        return existing

    token = secrets.token_urlsafe(24)
    PAIRING_FILE.parent.mkdir(parents=True, mode=0o700, exist_ok=True)
    with tempfile.NamedTemporaryFile(
        dir=PAIRING_FILE.parent, mode="w", encoding="ascii", delete=False
    ) as staged:
        staged.write(token + "\n")
    os.replace(staged.name, PAIRING_FILE)
    return token


def drop_health(snapshot):
    for key in HEALTH_FIELDS:
        snapshot.pop(key, None)
        snapshot.pop(key + "_until", None)


def clean_watch_cache(path):
    snapshot, _ = read_json_if_fresh(path, max_age=None)
    if snapshot and any(key in snapshot or key + "_until" in snapshot for key in HEALTH_FIELDS):
        drop_health(snapshot)
        atomic_write_json(path, snapshot)


def fresh_watch(snapshot, now):
    if snapshot is None:
        return None
    for key in WATCH_TTLS:
        expiry = key + "_until"
        if snapshot.get(expiry, 0) <= now:
            snapshot.pop(key, None)
            snapshot.pop(expiry, None)
    if "page" not in snapshot:
        snapshot.pop("page_name", None)
    return snapshot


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
        return {
            "cpu": value,
            "cpu_age_s": age,
            "cpu_window_s": window,
            "cpu_source": "visible-process" if self.source == "process" else "proc-stat",
            "cpu_status": self.state if value is not None or self.state != "ok" else "stale",
            "cpu_cores": self.cores,
        }


# IDs are shared with the watch, phone script and settings page.
def catalog_selection(header):
    if not re.fullmatch(r"[0-9,]{2,128}", header):
        return ()
    return tuple(sorted({int(i) for i in header.split(",")
                         if len(i) == 2 and 25 <= int(i) <= 67}))


def fields(value):
    return value if isinstance(value, dict) else {}


def reading_number(value, low, high):
    return value if type(value) in (int, float) and low <= value <= high else None


def numeric(value, low, high, fmt):
    number = reading_number(value, low, high)
    return fmt.format(number) if number is not None else None


def toggle(value):
    return ("ON" if value else "OFF") if type(value) is bool else None


def byte_count(value, suffix=""):
    value = reading_number(value, 0, 2**60)
    if value is None:
        return None
    for unit in ("B", "KB", "MB", "GB", "TB", "PB"):
        if value < 1024 or unit == "PB":
            return f"{value:.0f} {unit}{suffix}" if unit == "B" else f"{value:.1f} {unit}{suffix}"
        value /= 1024


def span(seconds):
    seconds = reading_number(seconds, 0, 31_536_000)
    if seconds is None:
        return None
    if seconds < 60:
        return "UNDER 1 MIN"
    minutes = math.ceil(seconds / 60)
    days, tail = divmod(minutes, 1440)
    hours, minutes = divmod(tail, 60)
    if days:
        return f"{days}D {hours}H"
    return f"{hours}H {minutes}M" if hours else f"{minutes} MIN"


def build_catalog(ids, extras, android_entry, custom_entry, pressure, now, wall):
    readings = []
    wanted = set(ids)
    android, aa = android_entry
    android = fields(android)

    def add(id, label, value, age, ttl, deadline=None):
        if id not in wanted:
            return
        until = int(wall + ttl - age) if age is not None else 0
        if deadline is not None:
            until = min(until, int(deadline))
        text = value.strip()[:200] if isinstance(value, str) and until > wall else ""
        readings.append({"id": id, "label": label[:32], "value": text, "until": until if text else 0})

    def group(source, rows):
        age = aa if source == "android" else extras[source][1]
        for id, label, value in rows:
            add(id, label, value, age, TTLS[source])

    bat, cal, env, pods, steps = (fields(extras[k][0]) for k in
                                 ("battery", "calendar", "environment", "airpods", "steps"))
    power = fields(android.get("power"))
    group("battery", (
        (25, "BAT TEMP", numeric(bat.get("temp"), -50, 120, "{:.1f}*C")),
        (26, "BAT VOLT", numeric(bat.get("voltage"), 0.01, 100, "{:.2f} V")),
        (29, "CYCLES", numeric(bat.get("cycles"), 0, 100000, "{:.0f}")),
        (30, "HEALTH", bat.get("health")),
        (31, "PLUG", bat.get("plugged") or ("UNPLUGGED" if bat.get("status") == "discharging" else None)),
    ))
    group("android", (
        (27, "BAT WATT", numeric(power.get("watts"), -500, 500, "{:+.1f} W")),
        (28, "FULL IN", span(power.get("chargeTime"))),
    ))

    modes = fields(android.get("modes"))
    sim = fields(android.get("sim"))
    carrier = sim.get("carrier")
    signal = numeric(sim.get("signal"), 0, 4, "{:.0f}/4")
    if isinstance(carrier, str) and carrier:
        signal = f"{signal} {carrier}" if signal else carrier
    net, previous = (fields(android.get(k)) for k in ("network", "prevNetwork"))
    uptime = reading_number(net.get("uptime"), 0, 31_536_000)
    previous_at = reading_number(previous.get("uptime"), 0, 31_536_000)
    elapsed = uptime - previous_at if uptime is not None and previous_at is not None else 0
    mobile = [reading_number(net.get(k), 0, 2**56) for k in ("mobileRx", "mobileTx")]

    def rate(key):
        current = reading_number(net.get(key), 0, 2**56)
        old = reading_number(previous.get(key), 0, 2**56)
        if 0 < elapsed <= 90 and current is not None and old is not None and current >= old:
            return byte_count((current - old) / elapsed, "/S")

    def used(key):
        sizes = fields(fields(android.get("system")).get(key))
        total = reading_number(sizes.get("total"), 1, 2**60)
        value = reading_number(sizes.get("used"), 0, total) if total else None
        return f"{value / total:.0%} USED" if value is not None else None

    group("android", (
        (32, "WI-FI", toggle(modes.get("wifi"))),
        (33, "CELL", signal if sim.get("present") else None),
        (34, "NET RX/S", rate("rx")),
        (35, "NET TX/S", rate("tx")),
        (36, "NET RX", byte_count(net.get("rx"))),
        (37, "NET TX", byte_count(net.get("tx"))),
        (38, "MOBILE", byte_count(sum(mobile)) if None not in mobile else None),
        (39, "UPTIME", span(fields(android.get("system")).get("uptime"))),
        (40, "ANDROID", used("storage")),
        (41, "AND RAM", used("memory")),
    ))
    group("steps", ((42, "PH STEPS", numeric(steps.get("today"), 0, 500_000, "{:.0f}")),))
    heading = fields(android.get("compass"))
    heading_text = numeric(heading.get("heading"), 0, 360, "{:.0f}*") if (
        heading.get("accuracy") in ("high", "medium")
    ) else None
    group("android", ((48, "MAG HEAD", heading_text),))
    trend = None
    if pressure and 0 <= now - pressure[-1][0] <= TTLS["environment"]:
        candidates = [(ts, value) for ts, value in pressure if 240 <= pressure[-1][0] - ts <= 900]
        if candidates:
            last_at, last_value = pressure[-1]
            ts, value = min(candidates, key=lambda sample: abs(last_at - sample[0] - 600))
            minutes = round((last_at - ts) / 60)
            trend = f"{last_value - value:+.1f} HPA/{minutes}M"
    group("environment", (
        (43, "LIGHT", numeric(env.get("light"), 0, 300_000, "{:.0f} LUX")),
        (44, "BARO", numeric(env.get("pressure"), 200, 1300, "{:.1f} HPA")),
        (45, "BARO ALT", numeric(env.get("altitude"), -1500, 20_000, "{:.0f} M")),
        (46, "AIR TEMP", numeric(env.get("temp"), -100, 100, "{:.1f}*C")),
        (47, "HUMIDITY", numeric(env.get("humidity"), 0, 100, "{:.0f}%")),
        (49, "BARO CHG", trend),
    ))

    def countdown(id, label, deadline, age, ttl):
        until = reading_number(deadline, wall, wall + 31_536_000)
        add(id, label, span(until - wall) if until else None, age, ttl, deadline=until)

    countdown(50, "EVENT IN", cal.get("start"), extras["calendar"][1], TTLS["calendar"])
    group("calendar", ((51, "EVENTS", numeric(cal.get("today"), 0, 10000, "{:.0f} TODAY")),))
    alarm = fields(android.get("alarm"))
    countdown(52, "ALARM IN", alarm.get("time") if alarm.get("set") else None, aa, TTLS["android"])

    media = fields(android.get("media"))
    duration = reading_number(media.get("duration"), 1, 86400)
    position = reading_number(media.get("position"), 0, duration) if duration else None
    volume = fields(android.get("volume"))
    group("android", (
        (53, "ARTIST", media.get("artist")),
        (54, "TRACK", f"{int(position)//60}:{int(position)%60:02d} / "
                      f"{int(duration)//60}:{int(duration)%60:02d}" if position is not None else None),
        (55, "VOLUME", "MUTED" if volume.get("muted") is True else
                       numeric(volume.get("level"), 0, 100, "{:.0f}%")),
        (61, "ALBUM", media.get("album")),
    ))
    for id, key, label in ((56, "left", "LEFT BUD"), (57, "right", "RGT BUD"),
                           (58, "case", "POD CASE"), (59, "mode", "POD MODE"),
                           (60, "headset", "HEADSET")):
        owl_pods = fields(android.get("airpods"))
        value, age, ttl = pods.get(key), extras["airpods"][1], TTLS["airpods"]
        if owl_pods.get("connected") and aa is not None and aa < ttl:
            if age is None or aa < age:
                value, age, ttl = owl_pods.get(key), aa, TTLS["android"]
        text = value if key == "mode" else numeric(value, 0, 100, "{:.0f}%")
        add(id, label, text, age, ttl)

    notifs = fields(android.get("notifications"))
    group("android", (
        (62, "INBOX", numeric(notifs.get("count"), 0, 10000, "{:.0f} PENDING")),
        (63, "DND", toggle(modes.get("dnd"))),
        (64, "RINGER", modes.get("ringer")),
    ))
    group("battery", ((65, "SAVER", toggle(bat.get("saver"))),))
    agents, agent_age = extras["agents"]
    add(66, "AGENTS", f"{len(agents)} ACTIVE" if isinstance(agents, list) else None,
        agent_age, TTLS["agents"])
    custom, age = custom_entry
    custom = fields(custom)
    ttl = reading_number(custom.get("ttl"), 15, 86400) or 300
    label = custom.get("label")
    add(67, label.strip() if isinstance(label, str) and label.strip() else "CUSTOM",
        custom.get("value"), age, ttl)
    return readings


class Sampler:
    """The request handler never sleeps, shells out, or scans /proc."""

    def __init__(self, source="auto", notify_low_battery=True):
        self.meter = CpuMeter(source)
        self.lock = threading.Lock()
        self.wake = threading.Event()
        self.stop_event = threading.Event()
        self.last_request = time.monotonic()
        self.last_watch_poll = None
        self.fast_until = self.last_request + FAST_FOR
        self.cache = {}
        self.extras = {}
        self.pressure = deque(maxlen=16)
        self.steps_until = 0
        self.watch_state = None
        self.watch_at = None
        self.last_watch_log = 0.0
        self.last_poll_log = 0.0
        self.notify_low_battery = notify_low_battery
        self.last_low_notify = 0.0
        self.cpu_report = self.meter.report(self.last_request)
        self.cpu_report_at = self.last_request
        self.next_due = {
            "ram": 0, "disk": 0, "agents": 0,
            "battery": 0, "calendar": 0, "environment": 0, "location": 0, "airpods": 0, "steps": 0,
        }
        self.thread = threading.Thread(target=self.run, daemon=True, name="omatime-sampler")
        self.phone_thread = threading.Thread(target=self.run_phone, daemon=True, name="omatime-phone")

    def start(self):
        self.thread.start()
        self.phone_thread.start()

    def stop(self):
        self.stop_event.set()
        self.wake.set()
        self.thread.join(timeout=4)
        self.phone_thread.join(timeout=4)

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
            for name, read, period in (("ram", ram, 10), ("disk", disk, 30)):
                if now >= self.next_due[name]:
                    self.next_due[name] = now + period
                    value = read()
                    if value is not None:
                        with self.lock:
                            self.cache[name] = (value, time.monotonic())
            if now >= self.next_due["agents"]:
                self.next_due["agents"] = now + 15
                agents = active_agents()
                with self.lock:
                    self.extras["agents"] = (agents, time.monotonic())
            with self.lock:
                interval = CPU_INTERVAL if time.monotonic() < self.fast_until else SLOW_INTERVAL
            delay = max(0.05, interval - (time.monotonic() - now))
            self.wake.wait(delay)
            self.wake.clear()

    def run_phone(self):
        """Dedicated worker for Omalauncher CLI calls so slow IPC never delays CPU sampling."""
        jobs = (
            ("location", location_info, 180),
            ("battery", battery_info, 30),
            ("calendar", calendar_next, 60),
            ("environment", environment_info, 60),
            ("airpods", airpods_info, 45),
            ("steps", steps_info, 45),
        )
        while not self.stop_event.is_set():
            now = time.monotonic()
            with self.lock:
                active = now - self.last_request <= ACTIVE_FOR
                wants_steps = now < self.steps_until
            if not active:
                self.wake.wait(30)
                continue
            ran_any = False
            for name, fn, period in jobs:
                if self.stop_event.is_set():
                    break
                if name == "steps" and not wants_steps:
                    continue
                if now >= self.next_due[name]:
                    self.next_due[name] = now + period
                    ran_any = True
                    val = fn()
                    ts = time.monotonic()
                    if val is not None:
                        with self.lock:
                            if name == "battery":
                                self.cache["battery"] = (val["level"], ts)
                            if name == "environment" and "pressure" in val:
                                self.pressure.append((ts, val["pressure"]))
                            self.extras[name] = (val, ts)
            self.wake.wait(5.0 if not ran_any else 1.0)

    def _fresh_extra(self, name, now):
        entry = self.extras.get(name)
        if not entry:
            return None, None
        val, ts = entry
        age = max(0.0, now - ts)
        if age < TTLS[name]:
            return val, round(age, 1)
        return None, round(age, 1)

    def _build_slots(self, now, cal, env, pods_cli, agents, android_data):
        slots = []
        # Slot 0: Next calendar event
        if cal and cal.get("value"):
            slots.append({"index": 0, "label": cal["label"], "value": cal["value"], "ttl": 300})

        # Slot 1: Now playing media (from companion .owl android.json)
        media = android_data.get("media") if isinstance(android_data, dict) else None
        if isinstance(media, dict) and media.get("title"):
            title = str(media.get("title") or "").strip()
            artist = str(media.get("artist") or "").strip()
            label = "PLAY" if media.get("playing") else "PAUSE"
            text = f"{title} - {artist}" if artist and len(title) < 12 else title
            slots.append({"index": 1, "label": label, "value": text, "ttl": 90})

        # Slot 2: Next alarm (from companion .owl android.json)
        alarm = android_data.get("alarm") if isinstance(android_data, dict) else None
        if isinstance(alarm, dict):
            if alarm.get("set") and isinstance(alarm.get("time"), (int, float)) and alarm["time"] > 0:
                dt = datetime.fromtimestamp(alarm["time"])
                now_dt = datetime.fromtimestamp(time.time())
                val = dt.strftime("%H:%M") if dt.date() == now_dt.date() else dt.strftime("%a %H:%M").upper()
                slots.append({"index": 2, "label": "ALARM", "value": val, "ttl": 300})
            elif alarm.get("set") is False:
                slots.append({"index": 2, "label": "ALARM", "value": "OFF", "ttl": 300})

        # Slot 3: Smart Omalauncher status (custom.json > AirPods > Agents > Inbox/DND > Env)
        custom, _ = read_json_if_fresh(CUSTOM_SLOT_FILE, max_age=3600)
        if custom and custom.get("value"):
            ttl = custom.get("ttl")
            ttl = int(ttl) if isinstance(ttl, (int, float)) and 15 <= ttl <= 86400 else 300
            slots.append({
                "index": 3,
                "label": str(custom.get("label") or "OMA"),
                "value": str(custom["value"]),
                "ttl": ttl,
            })
            return slots

        pods_owl = android_data.get("airpods") if isinstance(android_data, dict) else None
        if isinstance(pods_owl, dict) and pods_owl.get("connected") and pods_owl.get("summary"):
            slots.append({"index": 3, "label": "PODS", "value": str(pods_owl["summary"]), "ttl": 120})
        elif pods_cli and pods_cli.get("value"):
            slots.append({"index": 3, "label": pods_cli["label"], "value": pods_cli["value"], "ttl": 120})
        elif agents:
            text = "+".join(agents[:2])
            if len(agents) > 2:
                text = f"{len(agents)} ACTIVE"
            slots.append({"index": 3, "label": "AGENTS", "value": text, "ttl": 90})
        else:
            notifs = android_data.get("notifications") if isinstance(android_data, dict) else None
            modes = android_data.get("modes") if isinstance(android_data, dict) else None
            if isinstance(modes, dict) and modes.get("dnd"):
                slots.append({"index": 3, "label": "MODE", "value": "DND ON", "ttl": 120})
            elif isinstance(notifs, dict) and isinstance(notifs.get("count"), int) and notifs["count"] > 0:
                slots.append({"index": 3, "label": "INBOX", "value": f"{notifs['count']} UNREAD", "ttl": 120})
            elif isinstance(env, dict) and env.get("pressure") is not None:
                slots.append({"index": 3, "label": "BARO", "value": f"{round(env['pressure'])} HPA", "ttl": 180})
            elif isinstance(env, dict) and env.get("light") is not None:
                slots.append({"index": 3, "label": "LIGHT", "value": f"{round(env['light'])} LUX", "ttl": 180})
            else:
                slots.append({"index": 3, "label": "OMA", "value": "READY", "ttl": 120})
        return slots

    def record_watch(self, payload):
        if not isinstance(payload, dict):
            return False
        now_mono = time.monotonic()
        now_wall = int(time.time())
        bat = payload.get("battery")
        if "battery" not in payload and payload.get("health_shared") is False:
            with self.lock:
                if self.watch_state is not None:
                    drop_health(self.watch_state)
            return True
        if type(bat) is not int or not 0 <= bat <= 100:
            return False
        # Each report is a snapshot. Missing readings may no longer be available.
        snapshot = {"battery": bat}
        if isinstance(payload.get("charging"), bool):
            snapshot["charging"] = payload["charging"]
        health = payload.get("health")
        if payload.get("health_shared") is True and isinstance(health, dict):
            steps, bpm = health.get("steps"), health.get("bpm")
            if type(steps) is int and 0 <= steps <= 500000:
                snapshot["steps"] = steps
            if type(bpm) is int and 20 <= bpm <= 255:
                snapshot["bpm"] = bpm
        page = payload.get("page")
        if type(page) is int and 0 <= page < len(PAGE_NAMES):
            snapshot["page"] = page
            snapshot["page_name"] = PAGE_NAMES[page]
        for key, ttl in WATCH_TTLS.items():
            if key in snapshot:
                snapshot[key + "_until"] = now_wall + ttl
        snapshot.update(updated_at=now_wall, theme=theme(), connected=payload.get("connected") is not False)
        saved = dict(snapshot)
        drop_health(saved)
        with self.lock:
            prev_page = (self.watch_state or {}).get("page")
            self.watch_state = snapshot
            self.watch_at = now_mono
            atomic_write_json(WATCH_CACHE, saved)
            should_log = (
                self.last_watch_log == 0.0
                or prev_page != snapshot.get("page")
                or now_mono - self.last_watch_log >= 300
            )
            if should_log:
                self.last_watch_log = now_mono
            should_notify = (
                self.notify_low_battery
                and bat <= 15
                and snapshot.get("charging") is False
                and (not self.last_low_notify or now_mono - self.last_low_notify >= 3600)
            )
            if should_notify:
                self.last_low_notify = now_mono
        if should_log:
            ts = datetime.now().strftime("%H:%M:%S")
            charging = " chg" if snapshot.get("charging") else ""
            print(f"[{ts}] watch telemetry: {bat}%{charging} · {snapshot.get('page_name', 'unknown page')}", flush=True)
        if should_notify:
            cmd = launcher_command()
            if cmd:
                try:
                    subprocess.Popen(
                        [cmd, "notify", "Pebble Low Battery", f"{bat}% remaining"],
                        stdout=subprocess.DEVNULL,
                        stderr=subprocess.DEVNULL,
                    )
                except OSError:
                    pass
        return True

    def response(self, is_watch_poll=True, request_metrics=False, catalog_ids=()):
        now = time.monotonic()
        wall = time.time()
        with self.lock:
            gap = now - self.last_request
            was_idle = gap > ACTIVE_FOR
            was_fast = now < self.fast_until
            sampling_requested = is_watch_poll or request_metrics
            if sampling_requested:
                if request_metrics or gap <= FAST_FOR or was_idle:
                    self.fast_until = now + FAST_FOR
                self.last_request = now
            log_poll = False
            if is_watch_poll:
                prev_poll = self.last_watch_poll
                self.last_watch_poll = now
                if prev_poll is None or now - prev_poll > 120 or now - self.last_poll_log >= 600:
                    self.last_poll_log = now
                    log_poll = True
            faster = not was_fast and now < self.fast_until
            steps_requested = 42 in catalog_ids and now >= self.steps_until
            if 42 in catalog_ids:
                self.steps_until = now + ACTIVE_FOR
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
            bat_extra, _ = self._fresh_extra("battery", now)
            cal, _ = self._fresh_extra("calendar", now)
            env, _ = self._fresh_extra("environment", now)
            loc, loc_age = self._fresh_extra("location", now)
            if catalog_ids:
                extras = {name: self._fresh_extra(name, now) for name in
                          ("battery", "calendar", "environment", "airpods", "agents", "steps")}
                pressure = tuple(self.pressure)
            if loc:
                loc_age = max(loc_age, round(wall - loc["time"], 1))
                if loc_age >= TTLS["location"]:
                    loc = None
            pods_cli, _ = self._fresh_extra("airpods", now)
            agents, _ = self._fresh_extra("agents", now)
            current_watch = fresh_watch(self.watch_state, wall)
            watch_copy = dict(current_watch) if current_watch else None
            watch_age = round(max(0.0, now - self.watch_at), 1) if self.watch_at is not None else None
            poll_age = round(max(0.0, now - self.last_watch_poll), 1) if self.last_watch_poll is not None else None
        if sampling_requested and (was_idle or faster or steps_requested):
            self.wake.set()
        if log_poll:
            ts = datetime.now().strftime("%H:%M:%S")
            print(f"[{ts}] watch poll (/omatime/v1)", flush=True)

        theme_name = theme()
        pal = palette_for_current_theme(theme_name)
        android_data, android_age = read_json_if_fresh(ANDROID_CACHE, max_age=300)
        note = read_note_file()
        slots = self._build_slots(now, cal, env, pods_cli, agents or [], android_data or {})

        result.update(
            version=1,
            helper_version=HELPER_VERSION,
            widget_managed=WIDGET_MANAGED,
            theme=theme_name,
            palette=pal,
            palette_hex=[pebble64_to_hex(pal[i]) for i in (2, 5, 9, 4, 3, 8)] if pal else None,
            battery_charging=bat_extra["charging"] if bat_extra else None,
            battery_saver=bat_extra["saver"] if bat_extra else None,
            battery_temp=bat_extra["temp"] if bat_extra else None,
            note=note,
            slots=slots,
            agents=agents or [],
            environment=env,
            location={**loc, "age_s": loc_age} if loc else None,
            watch={**watch_copy, "age_s": watch_age} if watch_copy else None,
            last_poll_age_s=poll_age,
        )
        if catalog_ids:
            custom = read_json_if_fresh(CUSTOM_SLOT_FILE, max_age=3600) if 67 in catalog_ids else (None, None)
            result["catalog"] = build_catalog(catalog_ids, extras, (android_data, android_age),
                                              custom, pressure, now, wall)
        return result


class Feed(BaseHTTPRequestHandler):
    def _valid_host(self):
        return self.headers.get("Host") == f"127.0.0.1:{PORT}"

    def _require_pairing(self):
        authorization = self.headers.get_all("Authorization", [])
        if len(authorization) == 1 and compare_digest(
            authorization[0].encode("latin-1"), self.server.authorization
        ):
            return True
        self._send_json(401, {"error": "Pairing token required"})
        return False

    def _send_json(self, code, payload):
        raw = json.dumps(payload, allow_nan=False).encode("utf-8")
        self.send_response(code)
        self.send_header("Content-Type", "application/json")
        self.send_header("Content-Length", str(len(raw)))
        self.send_header("Cache-Control", "no-store")
        if code == 401:
            self.send_header("WWW-Authenticate", 'Bearer realm="OmaTime"')
        self.end_headers()
        try:
            self.wfile.write(raw)
        except (BrokenPipeError, ConnectionResetError):
            pass

    def do_GET(self):
        if not self._valid_host():
            self.send_error(404)
            return
        if self.path == "/omatime/v1/ready":
            self._send_json(200, {
                "version": 1, "helper_version": HELPER_VERSION, "widget_managed": WIDGET_MANAGED
            })
            return
        if self.path not in ("/omatime/v1", "/omatime/v1/status", "/omatime/v1/metrics"):
            self.send_error(404)
            return
        if not self._require_pairing():
            return
        if self.path == "/omatime/v1":
            ids = catalog_selection(self.headers.get("X-OmaTime-Catalog", ""))
            self._send_json(200, self.server.sampler.response(is_watch_poll=True, catalog_ids=ids))
        else:
            self._send_json(200, self.server.sampler.response(
                is_watch_poll=False, request_metrics=self.path.endswith("/metrics")
            ))

    def do_POST(self):
        if not self._valid_host() or self.path != "/omatime/v1/watch":
            self.send_error(404)
            return
        if not self._require_pairing():
            return
        try:
            length = int(self.headers.get("Content-Length") or "0")
        except ValueError:
            self.send_error(400)
            return
        if length <= 0 or length > 1024:
            self.send_error(400)
            return
        try:
            data = json.loads(self.rfile.read(length).decode("utf-8"))
        except (OSError, UnicodeDecodeError, ValueError):
            self.send_error(400)
            return
        if not self.server.sampler.record_watch(data):
            self.send_error(400)
            return
        self._send_json(200, {"ok": True})

    def log_message(self, *args):
        pass


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "--cpu-source",
        choices=("auto", "process", "stat"),
        default="auto",
        help="auto prefers visible processes in Omalauncher; stat on ordinary Linux",
    )
    parser.add_argument(
        "--diagnose",
        action="store_true",
        help="print a sample after warm-up without opening a server",
    )
    parser.add_argument(
        "--no-low-battery-notify",
        action="store_true",
        help="disable Omalauncher notifications when watch battery drops to <= 15%%",
    )
    args = parser.parse_args()
    sampler = Sampler(args.cpu_source, notify_low_battery=not args.no_low_battery_notify)
    if args.diagnose:
        sampler.start()
        try:
            time.sleep(2 * CPU_INTERVAL + 1)
            print(json.dumps(sampler.response(), indent=2))
        finally:
            sampler.stop()
        return
    with ThreadingHTTPServer(("127.0.0.1", PORT), Feed) as server:
        server.authorization = ("Bearer " + pairing_token()).encode("ascii")
        clean_watch_cache(WATCH_CACHE)
        server.daemon_threads = True
        server.sampler = sampler
        t = theme()
        pal = palette_for_current_theme(t)
        print(
            f"OmaTime helper {HELPER_VERSION} • theme {t or '(not found)'}"
            f"{' (palette ready)' if pal else ''}",
            flush=True,
        )
        print(
            f"CPU: {sampler.meter.source} • {CPU_WINDOW:g}s window after warm-up • loopback only",
            flush=True,
        )
        print("Leave this session running. Ctrl+C stops sync.", flush=True)
        print(f"Pairing token saved in {PAIRING_FILE}.", flush=True)
        sampler.start()
        try:
            server.serve_forever()
        except KeyboardInterrupt:
            pass
        finally:
            sampler.stop()


if __name__ == "__main__":
    main()
