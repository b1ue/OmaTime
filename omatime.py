#!/usr/bin/env python3
"""Optional read-only loopback feed for Omalauncher's Linux terminal."""
import json
from http.server import BaseHTTPRequestHandler, HTTPServer
from pathlib import Path
import re
import shutil
import subprocess
import time

HOME = Path.home()
THEME = HOME / ".local/state/omarchy/current/theme.name"
PORT = 17421


def theme():
    try:
        value = THEME.read_text(encoding="utf-8").strip().splitlines()[0]
        if re.fullmatch(r"[\w .-]{1,64}", value):
            return value
    except (OSError, ValueError, IndexError):
        pass
    return ""


def battery():
    try:
        v = json.loads(subprocess.check_output(
            ["omalauncher", "battery"], stderr=subprocess.DEVNULL, timeout=2))
        n = v.get("level")
        if isinstance(n, (float, int)) and 0 <= n <= 100:
            return int(n)
    except (OSError, subprocess.SubprocessError, ValueError, AttributeError):
        pass
    return None


def cpu_counts():
    with open("/proc/stat", encoding="ascii") as src:
        stats = list(map(int, src.readline().split()[1:9]))
    return sum(stats), sum(stats[3:5])


def sample():
    result = {"version": 1, "theme": theme(), "battery": battery()}
    try:
        disk = shutil.disk_usage(HOME)
        result["disk"] = round(100 * disk.used / disk.total)
    except (OSError, ZeroDivisionError):
        pass
    try:
        mem = {}
        for row in Path("/proc/meminfo").read_text().splitlines():
            if row.startswith(("MemAvailable:", "MemTotal:")):
                mem[row.split(":")[0]] = int(row.split()[1])
        result["ram"] = round(100 * (1 - mem["MemAvailable"] / mem["MemTotal"]))
    except (OSError, ValueError, KeyError, IndexError, ZeroDivisionError):
        pass
    try:
        total, idle = cpu_counts()
        time.sleep(0.2)
        end, free = cpu_counts()
        result["cpu"] = round(100 * (1 - (free - idle) / (end - total)))
    except (OSError, ValueError, ZeroDivisionError):
        pass
    return result


class Feed(BaseHTTPRequestHandler):
    def do_GET(self):
        if (self.headers.get("Host") != f"127.0.0.1:{PORT}" or
                self.path != "/omatime/v1"):
            self.send_error(404)
            return
        raw = json.dumps(sample()).encode("utf-8")
        self.send_response(200)
        self.send_header("Content-Type", "application/json")
        self.send_header("Content-Length", str(len(raw)))
        self.send_header("Cache-Control", "no-store")
        self.end_headers()
        self.wfile.write(raw)

    def log_message(self, *args):
        pass


if __name__ == "__main__":
    print("OmaTime • current theme", theme() or "(not found)")
    print("Leave this session running. Ctrl+C stops sync.")
    with HTTPServer(("127.0.0.1", PORT), Feed) as server:
        try:
            server.serve_forever()
        except KeyboardInterrupt:
            pass

