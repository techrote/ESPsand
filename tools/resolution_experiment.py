#!/usr/bin/env python3
"""Compile actual 8/16/32 shared dynamics fixtures without changing production files.

Requires Python 3 and g++. Pillow is optional for PNG contact sheets; raw native
JSONL frames and measurements are always written. Run from any directory.
"""

from __future__ import annotations

import argparse
import csv
import hashlib
import json
from pathlib import Path
import platform
import re
import subprocess
import tempfile


def run(command: list[str], cwd: Path) -> str:
    result = subprocess.run(command, cwd=cwd, check=True, capture_output=True, text=True)
    if result.stdout:
        print(result.stdout, end="", flush=True)
    return result.stdout


def contact_sheets(output: Path) -> None:
    try:
        from PIL import Image, ImageDraw, ImageFont
    except ImportError:
        print("Pillow unavailable: exact native JSONL captures are retained; PNG export skipped.")
        return
    font = ImageFont.load_default()
    selected_frames = (0, 30, 60, 120, 150, 180, 240)
    for population in ("fixed_cap", "matched_area"):
        for schedule in ("fixed_60hz", "normalized_travel"):
            canvas = Image.new("RGB", (1260, 626), (12, 16, 23))
            draw = ImageDraw.Draw(canvas)
            draw.text((12, 9), f"Actual shared dynamics | {population} | {schedule} | native area palette projection",
                      font=font, fill=(225, 230, 240))
            for row, width in enumerate((8, 16, 32)):
                path = output / f"{width}_{population}_{schedule}.jsonl"
                frames = [json.loads(line) for line in path.read_text().splitlines()]
                y = 35 + row * 194
                draw.text((12, y), f"{width} x {width} internal cells", font=font, fill=(185, 200, 220))
                for column, selected in enumerate(selected_frames):
                    frame = min(frames, key=lambda value: abs(value["frame"] - selected))
                    x = 12 + column * 178
                    for index, colour in enumerate(frame["rgb"]):
                        px = x + index % 8 * 19
                        py = y + 22 + index // 8 * 19
                        draw.rounded_rectangle((px, py, px + 16, py + 16), radius=3, fill=tuple(colour))
                    draw.text((x, y + 176), f'{frame["frame"] / 60:.1f}s, load {frame["load"]}',
                              font=font, fill=(150, 165, 185))
            canvas.save(output / f"{population}_{schedule}.png")


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--output", type=Path, default=Path(".build/resolution-experiment"))
    parser.add_argument("--frames", type=int, default=6000)
    parser.add_argument("--compiler", default="g++")
    args = parser.parse_args()
    if not 240 <= args.frames <= 600000:
        parser.error("--frames must be in 240..600000")
    root = Path(__file__).resolve().parents[1]
    output = args.output.resolve()
    output.mkdir(parents=True, exist_ok=True)
    include = root / "lib/espsand_core/include"
    sources = [root / "tools/resolution_probe.cpp"] + [root / "lib/espsand_core/src" / name for name in (
        "world.cpp", "input_frame.cpp", "dynamics.cpp", "world_renderer.cpp", "output_limiter.cpp")]
    original = (include / "espsand/sim/world.hpp").read_text()
    flags = ["-O2", "-std=c++17", "-Wall", "-Wextra", "-Wpedantic", "-Werror", "-fstack-usage"]
    measurements = []
    compiler = subprocess.check_output([args.compiler, "--version"], text=True).splitlines()[0]
    for width in (8, 16, 32):
        with tempfile.TemporaryDirectory(prefix=f"espsand-resolution-{width}-") as temporary:
            build = Path(temporary)
            overlay = build / "include/espsand/sim"
            overlay.mkdir(parents=True)
            modified = original
            for dimension in ("Width", "Height"):
                modified, replacements = re.subn(
                    rf"(inline constexpr std::size_t kWorld{dimension} = )16;",
                    rf"\g<1>{width};", modified)
                if replacements != 1:
                    raise RuntimeError(f"Expected exactly one production kWorld{dimension}=16 declaration")
            (overlay / "world.hpp").write_text(modified)
            objects = []
            for source in sources:
                obj = build / f"{source.stem}.o"
                run([args.compiler, *flags, "-I" + str(build / "include"), "-I" + str(include),
                     "-c", str(source), "-o", str(obj)], build)
                objects.append(str(obj))
            executable = build / "resolution_probe"
            run([args.compiler, *objects, "-o", str(executable)], build)
            run([str(executable), str(output), str(args.frames)], build)
            stack = build / "dynamics.su"
            if stack.exists():
                (output / f"host-dynamics-stack-{width}.tsv").write_text(stack.read_text())
        with (output / f"metrics_{width}.csv").open(newline="") as stream:
            measurements.extend(csv.DictReader(stream))
    provenance = {
        "source_commit": subprocess.check_output(["git", "rev-parse", "HEAD"], cwd=root, text=True).strip(),
        "compiler": compiler,
        "flags": flags,
        "host": platform.platform(),
        "source_dirty": bool(subprocess.check_output(["git", "status", "--porcelain"], cwd=root, text=True).strip()),
        "source_sha256": {str(path.relative_to(root)): hashlib.sha256(path.read_bytes()).hexdigest()
                          for path in [*sources, Path(__file__).resolve(), *sorted(include.rglob("*.hpp"))]},
        "production_world_unchanged": (include / "espsand/sim/world.hpp").read_text() == original,
        "fixture": "Seed7 hash-ranked samples in three disjoint normalized quadrants: water upper-left, oil lower-left, gel upper-right; 180 mass units/cell, ambient temperature.",
        "population_arms": "Fixed cap:15 cells/fluid at every grid. Matched area:round(15*N*N/256), giving4/15/60; the32 matched-area arm deliberately exceeds product admission and is an experiment only.",
        "scheduling_arms": "Fixed60Hz versus30/60/120Hz for8/16/32. Display60Hz; equal maximum cell travel per normalized world width in the latter arm. Each4s trace resets the fixture; frame captures show the first trace.",
        "limits": "This is an actual alternate-grid dynamics experiment, not a physically converged fluid solver. Mobility, thermal rates and per-step event budgets are not continuum-scaled. Ambient nonreactive fluids isolate transport; interaction timing is matched in wall time. Population placement is normalized in distribution, not cell-for-cell identical. Renderer is common native area-averaged shared palette, not the tuned production projection. Host timings and compiler stack records are not ESP32 measurements.",
        "measurements": measurements,
    }
    (output / "resolution-report.json").write_text(json.dumps(provenance, indent=2) + "\n")
    contact_sheets(output)
    print(f"Wrote {len(measurements)} actual simulation variants to {output}")


if __name__ == "__main__":
    main()
