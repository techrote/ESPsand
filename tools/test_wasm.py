#!/usr/bin/env python3
"""Check native/WebAssembly state and every projection using actual compiled C++.

Run tools/build_wasm.py first. This qualification needs Node and a native C++17
compiler; neither is needed to open the delivered standalone HTML in a browser.
"""
from __future__ import annotations

import argparse
import hashlib
import importlib.util
import json
from pathlib import Path
import shutil
import subprocess
import time

ROOT = Path(__file__).resolve().parents[1]
TIMINGS = {"step_us", "mean_step_us", "max_step_us", "render_us"}
SEEDS = ("1", "9007199254740993", "18446744073709551615")
CHECKPOINTS = (0, 1, 37, 120, 240, 360)


def semantic_state(snapshot):
    result = dict(snapshot)
    result["stats"] = {key: value for key, value in snapshot["stats"].items() if key not in TIMINGS}
    return result


def digest(value):
    return hashlib.sha256(json.dumps(value, sort_keys=True, separators=(",", ":")).encode()).hexdigest()


def intervention_trace(defaults):
    trace = []
    # Rational directions avoid differences in the trace generator itself.
    directions = ((0, 1), (.6, .8), (-1, 0), (0, -1), (.8, -.6), (0, 0))
    for tick in range(CHECKPOINTS[-1]):
        frame = dict(defaults)
        frame["gravity_x"], frame["gravity_y"] = directions[(tick // 60) % len(directions)]
        frame["gravity_magnitude"] = 0 if tick >= 300 else 1
        if tick % 47 == 0:
            frame.update(shake=.9, motion=.75, tap=.7, spin=-.8)
        if 80 <= tick < 107 or 230 <= tick < 250:
            frame.update(touch=1, touch_strength=.8, touch_position=(tick % 9) / 8)
        if tick in (100, 101, 102, 277):
            frame.update(combo=1, combo_event=1, noise=.5, noise_event=1)
        if 170 <= tick < 195:
            frame.update(gravity_confidence=0, shake=0, motion=0, tap=0, spin=0)
        trace.append(frame)
    return trace


def qualify(root, build_dir, output, node):
    runner = root / "tools/preview/wasm_parity.cjs"
    for path in (build_dir / "build.json", build_dir / "espsand_core.js", runner):
        if not path.is_file():
            raise RuntimeError(f"Required qualification input is missing: {path}")
    build = json.loads((build_dir / "build.json").read_text())
    spec = importlib.util.spec_from_file_location("espsand_native_preview", root / "tools/preview.py")
    preview = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(preview)
    native = preview.NativeCore()
    if native.fingerprint != build["core_fingerprint"]:
        raise RuntimeError("Native and WebAssembly source fingerprints differ; rebuild both")
    trace = intervention_trace(preview.DEFAULT_INPUT)
    cases = []
    started = time.perf_counter()
    for scene in native.catalogue["scenes"]:
        for seed in SEEDS:
            session = native.session(scene["id"], seed)
            case = {"scene": scene["id"], "name": scene["name"], "seed": seed, "checks": []}
            try:
                for tick in range(CHECKPOINTS[-1] + 1):
                    if tick in CHECKPOINTS:
                        state = semantic_state(session.snapshot())
                        case["checks"].append({
                            "tick": tick, "hash": state["hash"], "semantic_sha256": digest(state),
                            "field_digests": {key: digest(value) for key, value in state.items()},
                        })
                    if tick < CHECKPOINTS[-1]:
                        session.step(trace[tick])
            finally:
                session.close()
            cases.append(case)
    native_elapsed = time.perf_counter() - started
    payload = {
        "core_module": str((build_dir / "espsand_core.js").resolve()),
        "standalone_html": str((build_dir / "index.html").resolve()),
        "adapter": str((root / "tools/preview/wasm_adapter.js").resolve()),
        "metadata": build, "trace": trace, "cases": cases,
    }
    node_path = node or shutil.which("node")
    if not node_path:
        raise RuntimeError("Node is required for the WebAssembly parity qualification")
    process = subprocess.run(
        [node_path, str(runner)], input=json.dumps(payload), text=True,
        stdout=subprocess.PIPE, stderr=subprocess.PIPE, timeout=240, check=False,
    )
    try:
        wasm = json.loads(process.stdout)
    except json.JSONDecodeError as error:
        raise RuntimeError(f"WebAssembly runner did not return a report:\n{process.stderr}\n{process.stdout[:2000]}") from error
    report = {
        "schema": 1, "passed": process.returncode == 0 and wasm.get("passed", False),
        "core_fingerprint": native.fingerprint, "build_git_commit": build["git_commit"],
        "build_working_tree_dirty": build["working_tree_dirty"],
        "emscripten_version": build["emscripten_version"], "html_sha256": build["html_sha256"],
        "native_cpu_architecture": preview.platform.machine(),
        "native_elapsed_seconds": native_elapsed, "seeds": list(SEEDS),
        "trace_ticks": len(trace), "cases": len(cases), "checkpoints": list(CHECKPOINTS),
        "comparison_scope": "Every snapshot field except the four measured execution timings; all six LED projections, internal views, full cell/ecology state, population and bounded-work/output diagnostics included",
        "timing_domain": "host/native and Node/WebAssembly execution; no ESP32 timing or physical LED observations",
        "wasm": wasm,
    }
    output.parent.mkdir(parents=True, exist_ok=True)
    output.write_text(json.dumps(report, indent=2) + "\n")
    print(json.dumps(report, indent=2))
    if not report["passed"]:
        raise SystemExit(1)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--source-root", type=Path, default=ROOT)
    parser.add_argument("--build-dir", type=Path, default=ROOT / ".build/wasm")
    parser.add_argument("--output", type=Path, default=ROOT / ".build/wasm/parity.json")
    parser.add_argument("--node", help="Path to Node, used only during qualification")
    args = parser.parse_args()
    qualify(args.source_root.resolve(), args.build_dir.resolve(), args.output.resolve(), args.node)


if __name__ == "__main__":
    main()
