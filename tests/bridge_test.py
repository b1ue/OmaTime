"""Fixture and integration regressions for the read-only Omalauncher helper."""
import importlib.util
import json
import tempfile
import time
import unittest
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

    def test_response_cache_and_http(self):
        sampler=om.Sampler("stat")
        now=time.monotonic()
        sampler.cpu_report={"cpu":42,"cpu_age_s":0,"cpu_source":"proc-stat","cpu_window_s":15,"cpu_status":"ok"}
        sampler.cpu_report_at=now
        sampler.cache={"battery":(80,now),"ram":(35,now),"disk":(54,now)}
        with om.ThreadingHTTPServer(("127.0.0.1",0),om.Feed) as server:
            server.sampler=sampler
            thread=threading.Thread(target=server.serve_forever,daemon=True)
            thread.start()
            try:
                req=urllib.request.Request("http://127.0.0.1:%d/omatime/v1"%server.server_port,headers={"Host":"127.0.0.1:17421"})
                start=time.monotonic()
                with urllib.request.urlopen(req,timeout=1) as r: data=json.load(r)
                self.assertLess(time.monotonic()-start,0.5)
                self.assertEqual(data["version"],1)
                self.assertEqual(data["cpu"],42)
                self.assertEqual(data["ram"],35)
                sampler.cpu_report_at=now-31
                with urllib.request.urlopen(req,timeout=1) as r: data=json.load(r)
                self.assertIsNone(data["cpu"])
                self.assertEqual(data["ram"],35)
            finally:
                server.shutdown()
                thread.join(timeout=2)


if __name__=="__main__":
    unittest.main()
