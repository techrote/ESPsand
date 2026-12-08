#!/usr/bin/env python3
"""Native evaluator and HTTP boundary regressions, including atomic invalid replay rejection."""
from __future__ import annotations

import json
import socket
import subprocess
import sys
import time
import unittest
import urllib.error
import urllib.request

from preview import NativeCore, ROOT, parse_seed, validate_input


class NativeEvaluatorTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.core = NativeCore()

    def test_unsigned_64_bit_seed_is_lossless(self):
        for seed in (0, 1, 2**53 + 1, 2**64 - 1):
            session = self.core.session(2, str(seed))
            try:
                self.assertEqual(str(seed), session.snapshot()["seed"])
                session.step({"tap": 1})
                session.reset()
                self.assertEqual(str(seed), session.snapshot()["seed"])
            finally:
                session.close()
        for seed in (-1, 2**64, 1.25, True, "not-a-seed", "+1", "-0", "1_000"):
            with self.assertRaises(ValueError):
                parse_seed(seed)

    def test_invalid_control_types_and_scene_ids_are_rejected(self):
        for value in (True, "1", None, [], {}, float("inf"), float("nan")):
            with self.assertRaises(ValueError):
                validate_input({"tap": value})
        for scene in (True, "2", 2.5, None, -1, 22):
            with self.assertRaises(ValueError):
                self.core.session(scene, 1)
        self.assertEqual(31, parse_seed(" 0x1f "))

    def test_all_scenes_replay_identically_and_emit_limited_codes(self):
        for scene in self.core.catalogue["scenes"]:
            first = self.core.session(scene["id"], 2**53 + 1)
            second = self.core.session(scene["id"], 2**53 + 1)
            try:
                initial = first.snapshot()
                for tick in range(240):
                    controls = {"gravity_x": (tick // 60) % 2, "gravity_y": 1 - (tick // 60) % 2,
                                "shake": int(tick == 71), "tap": int(tick == 125),
                                "touch": int(tick % 30 == 0), "touch_position": .8,
                                "touch_strength": 1, "combo_event": int(tick == 160), "combo": 1}
                    first.step(controls)
                    second.step(json.loads(json.dumps(controls)))
                a, b = first.snapshot(), second.snapshot()
                self.assertTrue(a["valid"], scene["name"])
                for key in ("hash", "cells", "leds", "raw_leds", "coverage", "subpixel", "legacy", "motion"):
                    self.assertEqual(a[key], b[key], (scene["name"], key))
                for key in ("leds", "coverage", "subpixel", "legacy", "motion"):
                    self.assertLessEqual(sum(sum(p) for p in a[key]), 4096, (scene["name"], key))
                self.assertEqual(sum(sum(p) for p in a["leds"]), a["stats"]["frame_load"])
                self.assertEqual(a["hash"], first.snapshot()["hash"])
                first.reset()
                self.assertEqual(initial["hash"], first.snapshot()["hash"])
                self.assertEqual(initial["leds"], first.snapshot()["leds"])
            finally:
                first.close()
                second.close()


class HttpEvaluatorTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        # The child shares this test process's loopback namespace; no external service is needed.
        with socket.socket() as sock:
            sock.bind(("127.0.0.1", 0))
            cls.port = sock.getsockname()[1]
        cls.base = f"http://127.0.0.1:{cls.port}"
        cls.process = subprocess.Popen([sys.executable, str(ROOT / "tools/preview.py"),
                                        "--port", str(cls.port)], stdout=subprocess.PIPE,
                                       stderr=subprocess.STDOUT, text=True)
        deadline = time.monotonic() + 30
        while time.monotonic() < deadline:
            if cls.process.poll() is not None:
                raise RuntimeError(cls.process.stdout.read())
            try:
                with urllib.request.urlopen(cls.base + "/api/catalogue", timeout=1) as response:
                    cls.catalogue = json.load(response)
                    break
            except urllib.error.URLError:
                time.sleep(.05)
        else:
            cls.process.terminate()
            raise RuntimeError("Native evaluator did not start within 30 seconds")

    @classmethod
    def tearDownClass(cls):
        cls.process.terminate()
        try:
            cls.process.wait(timeout=5)
        except subprocess.TimeoutExpired:
            cls.process.kill()
            cls.process.wait()
        cls.process.stdout.close()

    def request(self, path, body=None, origin=None):
        headers = {"Content-Type": "application/json"}
        if origin:
            headers["Origin"] = origin
        req = urllib.request.Request(self.base + path,
                                     None if body is None else json.dumps(body).encode(),
                                     headers=headers)
        with urllib.request.urlopen(req, timeout=10) as response:
            return json.load(response)

    def test_twenty_scenes_static_ui_and_complete_catalogue(self):
        self.assertEqual(20, len(self.catalogue["scenes"]))
        self.assertEqual(22, len(self.catalogue["materials"]))
        self.assertEqual(8, self.catalogue["cell_bytes"])
        for path in ("/", "/app.js", "/style.css"):
            with urllib.request.urlopen(self.base + path) as response:
                self.assertGreater(len(response.read()), 100)

    def test_exact_steps_reset_and_invalid_trace_are_atomic(self):
        created = self.request("/api/session", {"scene": 17, "seed": "18446744073709551615"})
        key = created["session"]
        try:
            initial = created["state"]
            advanced = self.request("/api/step", {"session": key, "sequence": [{}, {"tap": 1}, {}]})["state"]
            self.assertEqual(3, advanced["tick"])
            with self.assertRaises(urllib.error.HTTPError) as rejected:
                self.request("/api/step", {"session": key, "sequence": [{}, {"bogus": 1}]})
            self.assertEqual(400, rejected.exception.code)
            current = self.request("/api/step", {"session": key, "steps": 0})["state"]
            self.assertEqual(advanced["hash"], current["hash"])
            self.assertEqual(advanced["leds"], current["leds"])
            reset = self.request("/api/reset", {"session": key})["state"]
            self.assertEqual(initial["hash"], reset["hash"])
            self.assertEqual(initial["leds"], reset["leds"])
            self.assertEqual("18446744073709551615", reset["seed"])
        finally:
            self.request("/api/close", {"session": key})

    def test_sessions_are_isolated_and_request_work_is_bounded(self):
        a = self.request("/api/session", {"scene": 6, "seed": "42"})
        b = self.request("/api/session", {"scene": 6, "seed": "42"})
        try:
            self.request("/api/step", {"session": a["session"], "steps": 60})
            still = self.request("/api/step", {"session": b["session"], "steps": 0})["state"]
            self.assertEqual(b["state"]["hash"], still["hash"])
            for count in (-1, 601, 1.5, True):
                with self.assertRaises(urllib.error.HTTPError) as rejected:
                    self.request("/api/step", {"session": a["session"], "steps": count})
                self.assertEqual(400, rejected.exception.code)
            with self.assertRaises(urllib.error.HTTPError) as rejected:
                self.request("/api/reset", {"session": a["session"]}, "https://unrelated.example")
            self.assertEqual(403, rejected.exception.code)
        finally:
            self.request("/api/close", {"session": a["session"]})
            self.request("/api/close", {"session": b["session"]})


if __name__ == "__main__":
    unittest.main(verbosity=2)
