#!/usr/bin/env python3
"""Compare current renderer against accepted pre-renaissance coverage projection.

Both are compiled against the current material registry. Baseline comparisons use only the
original twelve material identities. Timing is host process CPU time, never target-device time.
"""
from __future__ import annotations

import argparse
import json
import hashlib
import os
from pathlib import Path
import platform
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
BASELINE = "fd509bfdd3e1a84e9cf097635d3f25a98a345759"


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--baseline", default=BASELINE)
    parser.add_argument("--compiler", default=os.environ.get("CXX", "g++"))
    parser.add_argument("--output", type=Path)
    args = parser.parse_args()
    source = subprocess.check_output(
        ["git", "show", f"{args.baseline}:lib/espsand_core/src/world_renderer.cpp"],
        cwd=ROOT, text=True,
    )
    source = source.replace("RenderResult WorldRenderer::render(", "RenderResult render_baseline(")
    source = source.replace("const RenderConfig& config) const noexcept {",
                            "const RenderConfig& config) noexcept {")
    if "RenderResult render_baseline(" not in source:
        raise SystemExit("Baseline does not expose the supported WorldRenderer API")
    core = ROOT / "lib/espsand_core"
    with tempfile.TemporaryDirectory(prefix="espsand-renderer-") as temporary:
        directory = Path(temporary)
        baseline = directory / "baseline.cpp"
        baseline.write_text(source, encoding="utf-8")
        executable = directory / ("renderer_benchmark.exe" if os.name == "nt" else "renderer_benchmark")
        command = [args.compiler, "-O2", "-std=c++17", "-Wall", "-Wextra", "-Wpedantic", "-Werror",
                   f"-I{core / 'include'}", str(ROOT / "tools/renderer_benchmark.cpp"),
                   str(baseline), str(core / "src/world_renderer.cpp"),
                   str(core / "src/world.cpp"), "-o", str(executable)]
        subprocess.run(command, cwd=ROOT, check=True)
        result = json.loads(subprocess.check_output([str(executable)], text=True, cwd=ROOT))
    result["baseline_ref"] = args.baseline
    result["source_head"] = subprocess.check_output(["git", "rev-parse", "HEAD"], cwd=ROOT, text=True).strip()
    result["working_tree_dirty"] = bool(subprocess.check_output(
        ["git", "status", "--porcelain"], cwd=ROOT, text=True))
    digest = hashlib.sha256()
    for path in [ROOT / "tools/renderer_benchmark.cpp", core / "src/world_renderer.cpp",
                 core / "src/world.cpp"] + sorted((core / "include").rglob("*.hpp")):
        digest.update(str(path.relative_to(ROOT)).encode())
        digest.update(path.read_bytes())
    result["compiled_source_sha256"] = digest.hexdigest()
    result["compiler"] = subprocess.check_output([args.compiler, "--version"], text=True).splitlines()[0]
    result["host"] = platform.platform()
    result["comparison_scope"] = "Both projections use current registry; legacy material IDs only"
    text = json.dumps(result, indent=2) + "\n"
    if args.output:
        args.output.parent.mkdir(parents=True, exist_ok=True)
        args.output.write_text(text, encoding="utf-8")
    print(text, end="")


if __name__ == "__main__":
    main()
