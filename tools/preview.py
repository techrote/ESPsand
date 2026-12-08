#!/usr/bin/env python3
"""Local evaluator of the exact firmware C++ simulation, with no Python/JS simulation copy."""
from __future__ import annotations

import argparse
import ctypes
import hashlib
import json
import math
import os
import platform
import re
import secrets
import shutil
import subprocess
import sys
import time
from http.server import BaseHTTPRequestHandler, HTTPServer
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
WEB = ROOT / "tools" / "preview"
BUILD = ROOT / ".build" / "preview"
FIELDS = (
    "gravity_x", "gravity_y", "gravity_magnitude", "gravity_confidence", "shake", "motion",
    "tap", "spin", "combo", "combo_event", "touch", "touch_position", "touch_strength",
    "noise", "noise_event",
)
DEFAULT_INPUT = dict(zip(FIELDS, (0, 1, 1, 1, 0, 0, 0, 0, 0, 0, 0, .5, 0, 0, 0)))


def build_library(force=False):
    compiler = os.environ.get("CXX") or shutil.which("g++") or shutil.which("clang++")
    if not compiler:
        raise RuntimeError("A C++17 compiler is required. Install g++ or clang++, or set CXX.")
    sources = sorted((ROOT / "lib" / "espsand_core" / "src").glob("*.cpp")) + [WEB / "bridge.cpp"]
    headers = sorted((ROOT / "lib" / "espsand_core" / "include").rglob("*.hpp"))
    digest = hashlib.sha256()
    for path in sources + headers:
        digest.update(str(path.relative_to(ROOT)).encode())
        digest.update(path.read_bytes())
    fingerprint = digest.hexdigest()
    suffix = ".dll" if os.name == "nt" else ".dylib" if sys.platform == "darwin" else ".so"
    compiler_version = subprocess.check_output([compiler, "--version"], text=True).splitlines()[0]
    build_key = hashlib.sha256((fingerprint + compiler + compiler_version + "c++17-O2").encode()).hexdigest()[:16]
    # Immutable library names keep an open preview safe while a new source revision is built.
    target = BUILD / ("espsand_preview-" + build_key + suffix)
    if force or not target.exists():
        BUILD.mkdir(parents=True, exist_ok=True)
        command = [compiler, "-std=c++17", "-O2", "-Wall", "-Wextra", "-Wpedantic", "-Werror"]
        command += ["-shared"] if os.name == "nt" else ["-shared", "-fPIC"]
        command += ["-I" + str(ROOT / "lib" / "espsand_core" / "include")]
        command += [str(p) for p in sources] + ["-o", str(target)]
        print("Building native firmware-core preview…", file=sys.stderr)
        temporary = target.with_name(target.stem + "-building" + suffix)
        command[-1] = str(temporary)
        subprocess.run(command, cwd=ROOT, check=True)
        temporary.replace(target)
    return target, fingerprint


class NativeCore:
    def __init__(self, rebuild=False):
        target, self.fingerprint = build_library(rebuild)
        self.lib = ctypes.CDLL(str(target))
        self.lib.espsand_preview_create.argtypes = [ctypes.c_uint, ctypes.c_uint64]
        self.lib.espsand_preview_create.restype = ctypes.c_void_p
        self.lib.espsand_preview_destroy.argtypes = [ctypes.c_void_p]
        self.lib.espsand_preview_destroy.restype = None
        self.lib.espsand_preview_reset.argtypes = [ctypes.c_void_p, ctypes.c_uint, ctypes.c_uint64]
        self.lib.espsand_preview_reset.restype = None
        self.lib.espsand_preview_step.argtypes = [ctypes.c_void_p, ctypes.POINTER(ctypes.c_float), ctypes.c_uint]
        self.lib.espsand_preview_step.restype = None
        self.lib.espsand_preview_snapshot.argtypes = [ctypes.c_void_p]
        self.lib.espsand_preview_snapshot.restype = ctypes.c_char_p
        self.lib.espsand_preview_catalogue.restype = ctypes.c_char_p
        self.catalogue = json.loads(self.lib.espsand_preview_catalogue())
        self.catalogue["core_fingerprint"] = self.fingerprint
        self.catalogue["timing_domain"] = "host monotonic wall clock; scheduler noise included; not ESP32 device timing"

    def session(self, scene=2, seed=1):
        scene = parse_scene(scene)
        if scene not in {s["id"] for s in self.catalogue["scenes"]}:
            raise ValueError("Unknown product scene")
        return Session(self, scene, seed)


class Session:
    def __init__(self, core, scene, seed):
        self.core = core
        self.scene = scene
        self.seed = parse_seed(seed)
        self.handle = core.lib.espsand_preview_create(scene, self.seed)
        if not self.handle:
            raise MemoryError("Could not allocate native preview")
        self.last_used = time.monotonic()

    def close(self):
        if self.handle:
            self.core.lib.espsand_preview_destroy(self.handle)
            self.handle = None

    def reset(self, scene=None, seed=None):
        scene = self.scene if scene is None else parse_scene(scene)
        if scene not in {s["id"] for s in self.core.catalogue["scenes"]}:
            raise ValueError("Unknown product scene")
        seed = self.seed if seed is None else parse_seed(seed)
        self.scene, self.seed = scene, seed
        self.core.lib.espsand_preview_reset(self.handle, scene, seed)

    def step(self, controls=None, count=1):
        if isinstance(count, bool) or not isinstance(count, int) or not 0 <= count <= 600:
            raise ValueError("Steps must be between 0 and 600 per request")
        values = validate_input(controls)
        data = (ctypes.c_float * len(FIELDS))(*values)
        self.core.lib.espsand_preview_step(self.handle, data, count)
        self.last_used = time.monotonic()

    def snapshot(self):
        return json.loads(self.core.lib.espsand_preview_snapshot(self.handle))


def parse_seed(value):
    if isinstance(value, bool) or not isinstance(value, (str, int)):
        raise ValueError("Seed must be an unsigned 64-bit integer string or integer")
    if isinstance(value, str):
        value = value.strip()
        if not re.fullmatch(r"(?:[0-9]+|0[xX][0-9a-fA-F]+)", value):
            raise ValueError("Seed must be an unsigned 64-bit integer")
    seed = int(value, 0) if isinstance(value, str) and value.lower().startswith("0x") else int(value)
    if not 0 <= seed <= 0xffffffffffffffff:
        raise ValueError("Seed must be an unsigned 64-bit integer")
    return seed


def parse_scene(value):
    if isinstance(value, bool) or not isinstance(value, int):
        raise ValueError("Scene must be an integer")
    return value


def validate_input(controls):
    controls = {} if controls is None else controls
    if not isinstance(controls, dict):
        raise ValueError("Each input frame must be an object")
    unknown = set(controls) - set(FIELDS)
    if unknown:
        raise ValueError("Unknown input field: " + sorted(unknown)[0])
    raw = [controls.get(key, DEFAULT_INPUT[key]) for key in FIELDS]
    if any(isinstance(value, bool) or not isinstance(value, (int, float)) for value in raw):
        raise ValueError("Input values must be numbers")
    values = [float(value) for value in raw]
    if not all(math.isfinite(value) and abs(value) <= 1e30 for value in values):
        raise ValueError("Input values must be finite and representable as floats")
    return values


def serve(core, port):
    sessions = {}

    class Handler(BaseHTTPRequestHandler):
        def respond(self, status, body, content_type="application/json"):
            encoded = json.dumps(body, separators=(",", ":")).encode() if content_type == "application/json" else body
            self.send_response(status)
            self.send_header("Content-Type", content_type)
            self.send_header("Content-Length", str(len(encoded)))
            self.send_header("Cache-Control", "no-store")
            self.send_header("X-Content-Type-Options", "nosniff")
            self.end_headers()
            self.wfile.write(encoded)

        def do_GET(self):
            path = self.path.split("?", 1)[0]
            if path == "/api/catalogue":
                return self.respond(200, core.catalogue)
            files = {"/": ("index.html", "text/html; charset=utf-8"),
                     "/app.js": ("app.js", "text/javascript; charset=utf-8"),
                     "/style.css": ("style.css", "text/css; charset=utf-8")}
            if path not in files:
                return self.respond(404, {"error": "Not found"})
            name, mime = files[path]
            self.respond(200, (WEB / name).read_bytes(), mime)

        def do_POST(self):
            try:
                # A local development server: no cross-origin control, filesystem access or shell API.
                origin = self.headers.get("Origin")
                if origin and origin not in {f"http://127.0.0.1:{port}", f"http://localhost:{port}"}:
                    return self.respond(403, {"error": "Cross-origin requests are not accepted"})
                length = int(self.headers.get("Content-Length", "0"))
                if not 0 < length <= 1024 * 1024:
                    raise ValueError("Request body must be between 1 byte and 1 MiB")
                body = json.loads(self.rfile.read(length))
                if not isinstance(body, dict):
                    raise ValueError("Expected an object")
                if self.path == "/api/session":
                    for key, session in list(sessions.items()):
                        if time.monotonic() - session.last_used > 3600:
                            session.close()
                            del sessions[key]
                    if len(sessions) >= 16:
                        raise ValueError("Maximum 16 active evaluator sessions")
                    session = core.session(body.get("scene", 2), body.get("seed", 1))
                    key = secrets.token_urlsafe(18)
                    sessions[key] = session
                    return self.respond(200, {"session": key, "state": session.snapshot()})
                session = sessions.get(body.get("session"))
                if session is None:
                    return self.respond(404, {"error": "Session expired; reload the evaluator"})
                session.last_used = time.monotonic()
                if self.path == "/api/reset":
                    session.reset(body.get("scene"), body.get("seed"))
                elif self.path == "/api/step":
                    sequence = body.get("sequence")
                    if sequence is not None:
                        if not isinstance(sequence, list) or len(sequence) > 600:
                            raise ValueError("Trace chunk must contain at most 600 frames")
                        # Validate the complete chunk before any mutation, so an invalid later
                        # frame cannot partially advance a replay and then return an error.
                        for frame in sequence:
                            validate_input(frame)
                        for frame in sequence:
                            session.step(frame)
                    else:
                        session.step(body.get("input"), body.get("steps", 1))
                elif self.path == "/api/close":
                    session.close()
                    del sessions[body["session"]]
                    return self.respond(200, {"closed": True})
                else:
                    return self.respond(404, {"error": "Unknown operation"})
                self.respond(200, {"state": session.snapshot()})
            except (ValueError, TypeError, KeyError, OverflowError) as error:
                self.respond(400, {"error": str(error)})

        def log_message(self, fmt, *args):
            if len(args) < 2 or str(args[1]) not in ("200", "304"):
                super().log_message(fmt, *args)

    server = HTTPServer(("127.0.0.1", port), Handler)
    print(f"ESPsand native evaluator: http://127.0.0.1:{port}", flush=True)
    print(f"Core fingerprint: {core.fingerprint}", flush=True)
    try:
        server.serve_forever()
    finally:
        server.server_close()
        for session in sessions.values():
            session.close()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--port", type=int, default=8765)
    parser.add_argument("--build-only", action="store_true")
    parser.add_argument("--rebuild", action="store_true")
    args = parser.parse_args()
    core = NativeCore(args.rebuild)
    if args.build_only:
        print(json.dumps(core.catalogue, indent=2))
    else:
        serve(core, args.port)


if __name__ == "__main__":
    main()
