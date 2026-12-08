#!/usr/bin/env python3
"""Compile one immutable integrated core snapshot and qualify every product scene."""
from __future__ import annotations

import argparse
import csv
import hashlib
import json
import os
import platform
import resource
import subprocess
import sys
import tempfile
import time
from pathlib import Path


def command_output(arguments: list[str], cwd: Path) -> bytes:
    return subprocess.check_output(arguments, cwd=cwd)


def write_json(path: Path, value: dict) -> None:
    temporary = path.with_name(path.name + ".tmp")
    with temporary.open("w", encoding="utf-8") as stream:
        json.dump(value, stream, indent=2)
        stream.write("\n")
        stream.flush()
        os.fsync(stream.fileno())
    temporary.replace(path)


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--source-root", type=Path, default=Path(__file__).resolve().parents[1])
    parser.add_argument("--output", type=Path, default=Path(".build/product-endurance"))
    parser.add_argument("--compiler", default="c++")
    parser.add_argument("--endurance-ticks", type=int, default=216000)
    parser.add_argument("--burst-ticks", type=int, default=10000)
    args = parser.parse_args()
    if not 1 <= args.endurance_ticks <= 10000000 or not 1 <= args.burst_ticks <= 10000000:
        parser.error("Tick counts must be in 1..10000000")
    root = args.source_root.resolve()
    output = args.output.resolve()
    output.mkdir(parents=True, exist_ok=True)
    commit = command_output(["git", "rev-parse", "HEAD"], root).decode().strip()
    dirty_core = command_output(
        ["git", "status", "--porcelain", "--", "lib/espsand_core", "src/app/scene_runtime.cpp"], root
    ).decode().strip()
    if dirty_core:
        raise RuntimeError("Commit integrated core/runtime changes before exact-source qualification")
    paths = command_output(
        ["git", "ls-tree", "-r", "--name-only", commit, "lib/espsand_core"], root
    ).decode().splitlines()
    if not paths:
        raise RuntimeError("No integrated core found at --source-root")
    runtime_path = "src/app/scene_runtime.cpp"
    runtime = command_output(["git", "show", f"{commit}:{runtime_path}"], root)
    if b"0xE5007007ULL" not in runtime or b"config.event_budget = 12;" not in runtime or \
            b"config.reaction_budget = 12;" not in runtime:
        raise RuntimeError("Shipping seed/budgets changed; update the witness contract explicitly")
    harness = Path(__file__).with_name("product_endurance.cpp").resolve()
    flags = ["-std=c++17", "-O2", "-Wall", "-Wextra", "-Wpedantic", "-Werror"]
    compiler = command_output([args.compiler, "--version"], root).decode().splitlines()[0]
    manifest = {
        "source_root": str(root),
        "source_commit": commit,
        "snapshot_policy": "Committed core blobs are copied before compilation; later worktree changes cannot alter this run.",
        "compiler": compiler,
        "flags": flags,
        "host": platform.platform(),
        "machine": platform.machine(),
        "logical_cpu_count": os.cpu_count(),
        "load_average_start": os.getloadavg(),
        "model_seed": str(0xE5007007),
        "burst_seeds": ["1", "9007199254740993", "18446744073709551615"],
        "endurance_ticks_per_case": args.endurance_ticks,
        "burst_ticks_per_case": args.burst_ticks,
        "event_budget": 12,
        "reaction_budget": 12,
        "expected_cases": 100,
        "expected_primary_ticks": 40 * args.endurance_ticks + 60 * args.burst_ticks,
        "replay_interval": 256,
        "late_window": "Last quarter of each uninterrupted case, excluding initialization.",
        "checks": [
            "Both Models and both world/material/work bounds checked every tick",
            "Both product presenters execute every tick; all emitted RGB bytes agree every tick",
            "Exact post-scalar RGB sum equals the reported load and stays <=4096 every tick",
            "Every output channel matches the pinned driver's integer scalar transform",
            "Paired canonical state hashes checked initially, every256ticks and at the final tick",
            "Presentation leaves the primary Model hash unchanged at each checkpoint",
        ],
        "traces": {
            "rest": "Constant downward normalized gravity; no direct interventions.",
            "handling": "Eight fixed directions,180ticks each;8-tick shake every600;tap at240n+120;short spin after direction change;24tick slider window per720 at0.1/0.5/0.9;combo at1800n+900.",
            "bursts": "Eight-direction changes each tick;120ticks of simultaneous maximum shake/motion/tap/spin/edge-slider/combo/noise per240ticks;neutral missing-gravity sample every31;nonfinite input every997, sanitized by Model.",
        },
        "measurement_limits": "Host steady-clock timings measure one primary Model::step or one complete product presentation including overlays/config. Replay, checks, sorting and CSV writes are outside these timing intervals. Paired instances still add CPU contention. Quantiles use the sorted lower index floor((N-1)*p). Maxima include host scheduling interruptions and are not ESP32 WCET. Actual scene/frame activity is recorded without a universal visual-quality gate. This does not model GPIO/IMU acquisition, hardware frame scheduling or physical LEDs.",
        "harness_sha256": {
            str(harness.name): hashlib.sha256(harness.read_bytes()).hexdigest(),
            Path(__file__).name: hashlib.sha256(Path(__file__).read_bytes()).hexdigest(),
        },
        "source_sha256": {runtime_path: hashlib.sha256(runtime).hexdigest()},
    }
    with tempfile.TemporaryDirectory(prefix="espsand-product-endurance-") as temporary:
        snapshot = Path(temporary)
        for relative in paths:
            data = command_output(["git", "show", f"{commit}:{relative}"], root)
            target = snapshot / relative
            target.parent.mkdir(parents=True, exist_ok=True)
            target.write_bytes(data)
            manifest["source_sha256"][relative] = hashlib.sha256(data).hexdigest()
        include = snapshot / "lib/espsand_core/include"
        sources = sorted((snapshot / "lib/espsand_core/src").glob("*.cpp"))
        executable = output / "product_endurance"
        compile_command = [args.compiler, *flags, "-I" + str(include), str(harness),
                           *(str(source) for source in sources), "-o", str(executable)]
        print(f"Compiling committed integrated core {commit[:12]} once ({len(sources)} sources).", flush=True)
        subprocess.run(compile_command, cwd=root, check=True)
        manifest["executable_sha256"] = hashlib.sha256(executable.read_bytes()).hexdigest()
        write_json(output / "run-manifest.json", manifest)
        csv_path = output / "product-endurance.csv"
        summary_path = output / "product-endurance-summary.json"
        started = time.monotonic()
        cpu_before = resource.getrusage(resource.RUSAGE_CHILDREN)
        result = subprocess.run([str(executable), str(csv_path), str(summary_path),
                                 str(args.endurance_ticks), str(args.burst_ticks)], cwd=root, check=False)
        cpu_after = resource.getrusage(resource.RUSAGE_CHILDREN)
        manifest["native_exit_code"] = result.returncode
        manifest["wall_seconds"] = time.monotonic() - started
        manifest["native_child_cpu_seconds"] = (cpu_after.ru_utime + cpu_after.ru_stime -
                                                 cpu_before.ru_utime - cpu_before.ru_stime)
        manifest["load_average_end"] = os.getloadavg()
        with csv_path.open(newline="", encoding="utf-8") as stream:
            rows = list(csv.DictReader(stream))
        manifest["rows_written"] = len(rows)
        manifest["failed_cases"] = [
            {key: row[key] for key in ("scene", "trace", "seed", "completed_ticks", "failure")}
            for row in rows if row["passed"] != "1"
        ]
        manifest["summary"] = json.loads(summary_path.read_text()) if summary_path.exists() else None
        manifest["all_gates_passed"] = (result.returncode == 0 and len(rows) == 100 and
                                         not manifest["failed_cases"] and
                                         all(row["completed_ticks"] == row["requested_ticks"] for row in rows))
        manifest["csv_sha256"] = hashlib.sha256(csv_path.read_bytes()).hexdigest()
        write_json(output / "product-endurance-provenance.json", manifest)
        print(json.dumps({key: manifest[key] for key in
                          ("all_gates_passed", "rows_written", "failed_cases", "wall_seconds")}))
        return 0 if manifest["all_gates_passed"] else 1


if __name__ == "__main__":
    try:
        sys.exit(main())
    except (OSError, ValueError, RuntimeError, subprocess.CalledProcessError) as error:
        print(f"Product qualification failed: {error}", file=sys.stderr)
        sys.exit(2)
