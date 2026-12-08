#!/usr/bin/env python3
"""Validate and package retained native material evidence; never reruns a simulation."""

from __future__ import annotations

import argparse
import csv
import hashlib
import json
from pathlib import Path
import shutil
import subprocess
import zipfile


def digest(path: Path) -> str:
    return hashlib.sha256(path.read_bytes()).hexdigest()


def archive(path: Path, members: dict[str, Path]) -> None:
    with zipfile.ZipFile(path, "w", compression=zipfile.ZIP_DEFLATED, compresslevel=9) as output:
        for name, source in sorted(members.items()):
            info = zipfile.ZipInfo(name, date_time=(1980, 1, 1, 0, 0, 0))
            info.compress_type = zipfile.ZIP_DEFLATED
            output.writestr(info, source.read_bytes())


def checked_module(path: Path) -> tuple[dict, list[dict], dict[str, Path]]:
    config = json.loads((path / "fixture-config.json").read_text())
    with (path / "metrics.csv").open(newline="") as stream:
        metrics = list(csv.DictReader(stream))
    if len(metrics) != 8 or config["ticks"] != 216000:
        raise ValueError("Expected eight complete one-hour module scenes")
    frames = {}
    for row in metrics:
        if int(row["ticks"]) != 216000 or int(row["largest_material"]) > 15 or int(row["max_load"]) > 4096:
            raise ValueError("Module metrics violate a retained evidence bound")
        source = path / (row["scene"] + ".jsonl")
        snapshots = [json.loads(line) for line in source.read_text().splitlines()]
        if not snapshots or snapshots[-1]["tick"] != 216000:
            raise ValueError("Incomplete persisted scene capture")
        for snapshot in snapshots:
            pixels = snapshot["rgb"]
            materials = snapshot["materials"]
            if len(pixels) != 64 or len(materials) != 256:
                raise ValueError("Unexpected native frame dimensions")
            if any(len(pixel) != 3 or any(not 0 <= channel <= 255 for channel in pixel) for pixel in pixels):
                raise ValueError("Invalid emitted RGB code")
            if sum(sum(pixel) for pixel in pixels) != snapshot["load"] or snapshot["load"] > 4096:
                raise ValueError("Captured RGB does not match its exact emitted load")
            if any(not 0 <= material < 22 for material in materials):
                raise ValueError("Unknown material in retained capture")
            if any(materials.count(material) > 15 for material in range(1, 22)):
                raise ValueError("Captured population exceeds product admission")
        frames[source.name] = source
    return config, metrics, frames


def ember_strip(source: Path, target: Path) -> None:
    from PIL import Image, ImageDraw, ImageFont
    snapshots = [json.loads(line) for line in source.read_text().splitlines()]
    canvas = Image.new("RGB", (1030, 230), (12, 16, 23))
    draw = ImageDraw.Draw(canvas)
    font = ImageFont.load_default()
    draw.text((10, 8), "Ember contact front | shared module fixture, budgets 8, exposure 256 | emitted codes, no gain",
              font=font, fill=(220, 230, 240))
    for column, tick in enumerate((0, 6, 12, 18, 24, 30)):
        frame = next(frame for frame in snapshots if frame["tick"] == tick)
        x = 10 + column * 170
        draw.text((x, 29), f'tick {tick}, load {frame["load"]}', font=font, fill=(160, 175, 195))
        for index, colour in enumerate(frame["rgb"]):
            px, py = x + index % 8 * 19, 51 + index // 8 * 19
            draw.rounded_rectangle((px, py, px + 16, py + 16), radius=3, fill=tuple(colour))
    canvas.save(target)


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--rest", required=True, type=Path)
    parser.add_argument("--handling", required=True, type=Path)
    parser.add_argument("--resolution", required=True, type=Path)
    parser.add_argument("--rest-source", required=True)
    parser.add_argument("--handling-source", required=True)
    parser.add_argument("--output", type=Path, default=Path("docs/evidence/living-microcosms-002/materials"))
    args = parser.parse_args()
    root = Path(__file__).resolve().parents[1]
    configs, all_metrics, members = {}, {}, {}
    provenance = {}
    for mode, directory, commit in (("rest", args.rest, args.rest_source),
                                    ("handling", args.handling, args.handling_source)):
        config, metrics, frames = checked_module(directory)
        configs[mode], all_metrics[mode] = config, metrics
        for name, source in frames.items():
            members[mode + "/" + name] = source
        provenance[mode] = {"source_commit": commit,
                            "source_probe_sha256": hashlib.sha256(subprocess.check_output(
                                ["git", "show", commit + ":tools/material_probe.cpp"], cwd=root)).hexdigest(),
                            "input_sha256": {path.name: digest(path) for path in
                                             [directory / "metrics.csv", directory / "fixture-config.json", *frames.values()]}}
    resolution_report = json.loads((args.resolution / "resolution-report.json").read_text())
    if not resolution_report["production_world_unchanged"] or len(resolution_report["measurements"]) != 12:
        raise ValueError("Incomplete alternate-resolution report")
    resolution_frames = {path.name: path for path in args.resolution.glob("*.jsonl")}
    if len(resolution_frames) != 12:
        raise ValueError("Expected twelve native resolution captures")
    for path in resolution_frames.values():
        snapshots = [json.loads(line) for line in path.read_text().splitlines()]
        if not snapshots or snapshots[-1]["frame"] != 240:
            raise ValueError("Incomplete native resolution trace")
    output = args.output.resolve()
    output.mkdir(parents=True, exist_ok=True)
    for mode, directory in (("rest", args.rest), ("handling", args.handling)):
        shutil.copyfile(directory / "metrics.csv", output / f"module-{mode}-metrics.csv")
    (output / "module-configs.json").write_text(json.dumps(configs, indent=2) + "\n")
    archive(output / "module-native-frames.zip", members)
    archive(output / "resolution-native-frames.zip", resolution_frames)
    shutil.copyfile(args.resolution / "resolution-report.json", output / "resolution-report.json")
    for population in ("fixed_cap", "matched_area"):
        shutil.copyfile(args.resolution / f"{population}_normalized_travel.png",
                        output / f"resolution-{population.replace('_', '-')}.png")
    for width in (8, 16, 32):
        shutil.copyfile(args.resolution / f"host-dynamics-stack-{width}.tsv",
                        output / f"host-dynamics-stack-{width}.tsv")
    ember_strip(args.rest / "ember_vein.jsonl", output / "module-ember-front.png")
    manifest = {"module_runs": provenance,
                "compiler_command": "g++ -O2 -std=c++17 -Wall -Wextra -Wpedantic -Werror -Ilib/espsand_core/include tools/material_probe.cpp lib/espsand_core/src/*.cpp",
                "nominal_seconds_per_scene": 3600,
                "total_module_updates": sum(int(row["ticks"]) for rows in all_metrics.values() for row in rows),
                "resolution_source_commit": resolution_report["source_commit"],
                "artifact_sha256": {path.name: digest(path) for path in sorted(output.iterdir())
                                    if path.is_file() and path.name not in ("manifest.json", "README.md")}}
    bundle = output / "source-history.bundle"
    if bundle.exists():
        subprocess.run(["git", "bundle", "verify", str(bundle)], cwd=root, check=True,
                       capture_output=True, text=True)
        heads = subprocess.check_output(["git", "bundle", "list-heads", str(bundle)], cwd=root,
                                        text=True).splitlines()
        if not any(line.split()[0] == args.rest_source for line in heads):
            raise ValueError("Source bundle does not expose the measured rest commit")
        subprocess.run(["git", "merge-base", "--is-ancestor", args.handling_source, args.rest_source],
                       cwd=root, check=True)
        header = bundle.read_bytes().split(b"\n\n", 1)[0].decode("ascii")
        manifest["source_bundle"] = {
            "path": bundle.name,
            "prerequisites": [line[1:].split()[0] for line in header.splitlines() if line.startswith("-")],
            "head_commit": args.rest_source,
            "head_tree": subprocess.check_output(["git", "rev-parse", args.rest_source + "^{tree}"],
                                                  cwd=root, text=True).strip(),
        }
    (output / "manifest.json").write_text(json.dumps(manifest, indent=2) + "\n")
    print(f"Validated and packaged {manifest['total_module_updates']} module updates plus 12 alternate-grid variants")


if __name__ == "__main__":
    main()
