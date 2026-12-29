"""Fixture and loopback integration regressions for the Omalauncher helper."""
import importlib.util
import json
import tempfile
import time
import unittest
from http.client import HTTPConnection
from pathlib import Path
from unittest.mock import patch
import urllib.request
import threading

spec = importlib.util.spec_from_file_location("omatime", Path(__file__).resolve().parents[1]/"bridge"/"omatime.py")
om = importlib.util.module_from_spec(spec)
spec.loader.exec_module(om)


class TestCpu(unittest.TestCase):
    def test_cpu_stat_freeze_and_reset(self):
        m=om.CpuMeter("stat", launcher=False)
        m.cores=8
        a=(100,0,100,800,0,0,0,0)
        b=(140,0,100,860,0,0,0,0)
        m.observe(a,0,8)
        m.observe(a,5,8)
        self.assertIsNone(m.report(5)["cpu"])
        m.observe(b,10,8)
        self.assertEqual(m.report(10)["cpu"],40)
        m.observe(b,15,8)
        self.assertEqual(m.report(15)["cpu"],40)
        self.assertEqual(m.report(15)["cpu_age_s"],5)
        m.observe(a,20,8)
        self.assertEqual(m.report(20)["cpu"],40)
        self.assertIsNone(m.report(41)["cpu"])

    def test_process_delta_pid_reuse_disappearing_and_zero(self):
        m=om.CpuMeter("process",launcher=True)
        m.hz=100
        m.cores=8
        m.observe({(1,1):100,(2,1):200,(3,1):50},0,8)
        # 1 uses two core-seconds out of 8*5 = 5%; new PID 3 isn't
        # mistaken for the exited process; PID 2 exit can't subtract load.
        m.observe({(1,1):300,(3,2):900},5,8)
        self.assertEqual(m.report(5)["cpu"],5)
        m.observe({(1,1):700,(3,2):900},10,8)
        self.assertEqual(m.report(10)["cpu"],8)
        m.observe({(1,1):700,(3,2):900},15,8)
        self.assertEqual(m.report(15)["cpu"],5)
        m.observe({(1,1):700,(3,2):900},20,8)
        m.observe({(1,1):700,(3,2):900},25,8)
        m.observe({(1,1):700,(3,2):900},30,8)
        self.assertEqual(m.report(30)["cpu"],0)

    def test_auto_fallback_does_not_mix_counters(self):
        m=om.CpuMeter("auto",launcher=False)
        a=(100,0,100,800,0,0,0,0)
        m.observe(a,0,8)
        for t in (5,10,15): m.observe(a,t,8)
        self.assertEqual(m.source,"process")
        self.assertFalse(m.history)
        m.observe({(1,1):1},20,8)
        self.assertIsNone(m.report(20)["cpu"])

    def test_stat_parsing(self):
        with tempfile.TemporaryDirectory() as d:
            proc=Path(d)
            (proc/"stat").write_text("cpu 10 0 20 100 5 0 0 0 999 999\n")
            self.assertEqual(om.cpu_stat(proc),(10,0,20,100,5,0,0,0))
            pid=proc/"123";pid.mkdir()
            fields=["0"]*22
            fields[11]="77";fields[12]="13";fields[19]="1000"
            (pid/"stat").write_text("123 (name with ) parens) "+" ".join(fields))
            self.assertEqual(om.process_ticks(proc),{(123,1000):90})

    def test_catalog_filters_and_preserves_source_expiry(self):
        now, wall = 1000, 1797712920
        battery = {"level": 80, "temp": 30, "voltage": 4.2, "cycles": 0, "saver": False}
        extras = {source: (None, None) for source in
                  ("battery", "calendar", "environment", "airpods", "agents", "steps")}
        extras.update(battery=(battery, 20), steps=({"today": 0}, 15),
                      environment=({"pressure": 1006.5}, 10),
                      calendar=({"start": wall + 70, "today": 2}, 30))
        android = {
            "network": {"rx": 40960, "tx": 0, "uptime": 100},
            "prevNetwork": {"rx": 20480, "tx": 999, "uptime": 80},
            "modes": {"dnd": False, "wifi": False},
            "notifications": {"count": 2, "items": ["private text"]},
            "compass": {"heading": 23, "accuracy": "unreliable"},
        }
        ids = om.catalog_selection("25,29,32,34,35,42,45,48,49,50,62,63,67,67,00,74")
        self.assertEqual(om.catalog_selection("25,x,30"), ())
        self.assertEqual(om.catalog_selection(",".join(str(i) for i in range(25, 68))), tuple(range(25, 68)))
        pressure = ((400, 1005.0), (990, 1006.5))
        custom = ({"ttl": 30, "value": "TEST"}, 40)

        def collect(age):
            items = om.build_catalog(ids, extras, (android, age), custom, pressure, now, wall)
            return {item["id"]: item for item in items}

        readings = collect(25)
        available = {i for i, item in readings.items() if item["until"]}
        self.assertEqual(available, {25, 29, 32, 34, 42, 49, 50, 62, 63})
        self.assertEqual((readings[48]["label"], readings[48]["value"]), ("MAG HEAD", ""))
        self.assertEqual(readings[29]["value"], "0")
        self.assertEqual(readings[34]["value"], "1.0 KB/S")
        self.assertEqual(readings[42]["value"], "0")
        self.assertEqual(readings[49]["value"], "+1.5 HPA/10M")
        self.assertEqual(readings[50]["until"], wall + 70)
        self.assertEqual(readings[62]["value"], "2 PENDING")
        self.assertEqual(readings[63]["value"], "OFF")
        self.assertEqual(readings[63]["until"], wall + om.TTLS["android"] - 25)
        self.assertEqual(collect(90)[63]["until"], 0)

    def test_response_cache_and_http(self):
        sampler=om.Sampler("stat")
        now=time.monotonic()
        sampler.cpu_report={"cpu":42,"cpu_age_s":0,"cpu_source":"proc-stat","cpu_window_s":15,"cpu_status":"ok"}
        sampler.cpu_report_at=now
        sampler.cache={"battery":(80,now),"ram":(35,now),"disk":(54,now)}
        with om.ThreadingHTTPServer(("127.0.0.1",0),om.Feed) as server:
            server.sampler=sampler
            server.authorization = b"Bearer " + b"T" * 32
            headers = {"Host": "127.0.0.1:17421", "Authorization": server.authorization.decode()}
            thread=threading.Thread(target=server.serve_forever,daemon=True)
            thread.start()
            try:
                req=urllib.request.Request("http://127.0.0.1:%d/omatime/v1"%server.server_port,headers=headers)
                start=time.monotonic()
                with urllib.request.urlopen(req,timeout=1) as r: data=json.load(r)
                self.assertLess(time.monotonic()-start,0.5)
                self.assertEqual(data["version"],1)
                self.assertEqual(data["cpu"],42)
                self.assertEqual(data["ram"],35)
                self.assertNotIn("catalog", data)
                with sampler.lock:
                    sampler.extras["battery"] = ({"level":80, "temp":32, "charging":False, "saver":False}, now)
                catalog_req = urllib.request.Request(req.full_url, headers={**headers, "X-OmaTime-Catalog": "25"})
                with urllib.request.urlopen(catalog_req, timeout=1) as r:
                    self.assertEqual([item["value"] for item in json.load(r)["catalog"]], ["32.0*C"])
                sampler.cpu_report_at=now-31
                with urllib.request.urlopen(req,timeout=1) as r: data=json.load(r)
                self.assertIsNone(data["cpu"])
                self.assertEqual(data["ram"],35)
                # 0.4.0: POST /omatime/v1/watch and GET /omatime/v1/status
                with tempfile.TemporaryDirectory() as td:
                    watch_file = Path(td) / "watch.json"
                    with patch.object(om, "WATCH_CACHE", watch_file):
                        body = json.dumps({
                            "battery": 84, "charging": False, "page": 1,
                            "health_shared": True, "health": {"steps": 4321, "bpm": 72},
                        }).encode()
                        preq = urllib.request.Request(
                            "http://127.0.0.1:%d/omatime/v1/watch" % server.server_port,
                            data=body,
                            method="POST",
                            headers={**headers, "Content-Type": "application/json"},
                        )
                        with urllib.request.urlopen(preq, timeout=1) as r:
                            self.assertEqual(json.load(r), {"ok": True})
                        saved = json.loads(watch_file.read_text())
                        self.assertEqual(saved["battery"], 84)
                        self.assertEqual(saved["page_name"], "Shell")
                        self.assertNotIn("steps", saved)
                        self.assertNotIn("bpm", saved)
                        sreq = urllib.request.Request(
                            "http://127.0.0.1:%d/omatime/v1/status" % server.server_port,
                            headers=headers,
                        )
                        with urllib.request.urlopen(sreq, timeout=1) as r:
                            sdata = json.load(r)
                        self.assertEqual(sdata["watch"]["steps"], 4321)
                        self.assertEqual(sdata["watch"]["bpm"], 72)
            finally:
                server.shutdown()
                thread.join(timeout=2)

    def test_pairing_token_is_private_and_survives_restart(self):
        with tempfile.TemporaryDirectory() as root:
            path = Path(root) / "cache" / "bridge.token"
            with patch.object(om, "PAIRING_FILE", path):
                token = om.pairing_token()
                self.assertRegex(token, r"^[A-Za-z0-9_-]{32}$")
                self.assertEqual(path.stat().st_mode & 0o777, 0o600)
                self.assertEqual(om.pairing_token(), token)

    def test_protected_routes_require_pairing_before_accessing_data(self):
        sampler = om.Sampler("stat", notify_low_battery=False)
        previous_request = sampler.last_request
        with om.ThreadingHTTPServer(("127.0.0.1", 0), om.Feed) as server:
            server.sampler = sampler
            server.authorization = b"Bearer " + b"T" * 32
            thread = threading.Thread(target=server.serve_forever, daemon=True)
            thread.start()
            try:
                cases = [
                    ("GET", "/omatime/v1", None),
                    ("GET", "/omatime/v1/status", None),
                    ("GET", "/omatime/v1/metrics", None),
                    ("POST", "/omatime/v1/watch", '{"battery":99}'),
                ]
                for token in (None, "Bearer " + "Z" * 32):
                    for method, path, body in cases:
                        headers = {"Host": f"127.0.0.1:{om.PORT}"}
                        if token is not None:
                            headers["Authorization"] = token
                        connection = HTTPConnection("127.0.0.1", server.server_port, timeout=1)
                        try:
                            connection.request(method, path, body=body, headers=headers)
                            response = connection.getresponse()
                            self.assertEqual(response.status, 401)
                            self.assertEqual(json.load(response), {"error": "Pairing token required"})
                        finally:
                            connection.close()
                ready = urllib.request.Request(
                    f"http://127.0.0.1:{server.server_port}/omatime/v1/ready",
                    headers={"Host": f"127.0.0.1:{om.PORT}"},
                )
                with urllib.request.urlopen(ready, timeout=1) as response:
                    self.assertEqual(set(json.load(response)), {"version", "helper_version", "widget_managed"})
                self.assertEqual(sampler.last_request, previous_request)
                self.assertIsNone(sampler.watch_state)
                self.assertIsNone(sampler.last_watch_poll)
            finally:
                server.shutdown()
                thread.join(timeout=2)

    def test_watch_readings_expire_and_clear(self):
        with tempfile.TemporaryDirectory() as root, patch.object(om.time, "time") as clock:
            watch_file = Path(root) / "watch.json"
            clock.return_value = 1800000000
            sampler = om.Sampler("stat", notify_low_battery=False)
            with patch.object(om, "WATCH_CACHE", watch_file):
                report = {"battery": 84, "steps": 100, "bpm": 72}
                self.assertTrue(sampler.record_watch(report))
                self.assertNotIn("steps", sampler.response(is_watch_poll=False)["watch"])
                sampler.record_watch({"battery": 84, "health_shared": True, "health": {"steps": 100, "bpm": 72}})
                clock.return_value += 120
                watch = sampler.response(is_watch_poll=False)["watch"]
                self.assertNotIn("bpm", watch)
                self.assertEqual(watch["steps"], 100)
                self.assertEqual(watch["battery"], 84)

                sampler.record_watch({"battery": 83, "health_shared": True})
                self.assertNotIn("steps", sampler.response(is_watch_poll=False)["watch"])
                sampler.record_watch({"battery": 84, "health_shared": True, "health": {"steps": 100, "bpm": 72}})
                last_seen = sampler.watch_state["updated_at"]
                self.assertTrue(sampler.record_watch({"health_shared": False}))
                watch = sampler.response(is_watch_poll=False)["watch"]
                self.assertNotIn("bpm", watch)
                self.assertNotIn("steps", watch)
                self.assertEqual(watch["updated_at"], last_seen)

                clock.return_value += 180
                self.assertNotIn("battery", sampler.response(is_watch_poll=False)["watch"])
                watch_file.write_text(json.dumps(report), encoding="utf-8")
                om.clean_watch_cache(watch_file)
                self.assertEqual(json.loads(watch_file.read_text()), {"battery": 84})

    def test_passive_status_does_not_keep_sampler_awake(self):
        sampler = om.Sampler("stat")
        before = sampler.last_request
        with patch.object(om.time, "monotonic", return_value=before + om.ACTIVE_FOR + 1):
            sampler.response(is_watch_poll=False)
            self.assertEqual(sampler.last_request, before)
            self.assertIsNone(sampler.last_watch_poll)
            self.assertFalse(sampler.wake.is_set())
            sampler.response(is_watch_poll=False, request_metrics=True)
            self.assertGreater(sampler.fast_until, sampler.last_request)
            self.assertIsNone(sampler.last_watch_poll)
            self.assertTrue(sampler.wake.is_set())

    def test_location_uses_time_of_fix(self):
        sampler = om.Sampler("stat")
        with patch.object(om.time, "time", return_value=1800000000):
            sampler.extras["location"] = ({"lat": 35, "lon": -82, "time": 1799999401}, time.monotonic())
            self.assertEqual(sampler.response()["location"]["age_s"], 599)
            sampler.extras["location"][0]["time"] -= 1
            self.assertIsNone(sampler.response()["location"])

    def test_palette_extraction_dark_and_light(self):
        dark_toml = 'mode = "dark"\nbackground = "#000000"\nforeground = "#AAAAAA"\naccent = "#00AA00"\nyellow = "#FFFF55"\n'
        mode, cols = om.parse_colors_toml(dark_toml)
        pal = om.palette_from_colors(mode, cols)
        self.assertEqual(len(pal), 10)
        self.assertTrue(all(192 <= b <= 255 for b in pal))
        self.assertEqual(pal[0], 0xC0)
        self.assertNotEqual(pal[0], pal[8])
        light_toml = 'mode = "light"\nbackground = "#F6F6EF"\nforeground = "#333333"\naccent = "#FF6600"\n'
        mode2, cols2 = om.parse_colors_toml(light_toml)
        pal2 = om.palette_from_colors(mode2, cols2)
        self.assertEqual(pal2[0], 0xFF)
        self.assertNotEqual(pal2[0], pal2[8])
        self.assertNotEqual(pal2[0], pal2[1])

    def test_slots_and_note_sanitization(self):
        self.assertEqual(om.sanitize_note("  Build OK! #42  "), "BUILD OK 42")
        sampler = om.Sampler("stat")
        slots = sampler._build_slots(
            time.monotonic(),
            {"label": "NEXT", "value": "14:00 Standup"},
            {"light": 42.0},
            None,
            ["CODEX", "AGY"],
            {
                "media": {"playing": True, "title": "Intro", "artist": "M83"},
                "alarm": {"set": False},
            },
        )
        by_idx = {s["index"]: s for s in slots}
        self.assertEqual(by_idx[0]["value"], "14:00 Standup")
        self.assertEqual(by_idx[1]["label"], "PLAY")
        self.assertEqual(by_idx[2]["value"], "OFF")
        self.assertEqual(by_idx[3]["label"], "AGENTS")
        self.assertEqual(by_idx[3]["value"], "CODEX+AGY")


if __name__=="__main__":
    unittest.main()
