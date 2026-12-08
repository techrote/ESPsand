#!/usr/bin/env python3
"""Package existing compiled artifacts with exact-source identities; never contacts a board."""
from __future__ import annotations

import argparse
import hashlib
import json
from pathlib import Path
import subprocess
import zipfile

ROOT = Path(__file__).resolve().parents[1]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--output", type=Path, default=ROOT / ".build/delivery")
    args = parser.parse_args()
    commit = subprocess.check_output(["git", "rev-parse", "HEAD"], cwd=ROOT, text=True).strip()
    tree = subprocess.check_output(["git", "rev-parse", "HEAD^{tree}"], cwd=ROOT, text=True).strip()
    dirty = subprocess.check_output(["git", "status", "--porcelain", "--untracked-files=no"], cwd=ROOT, text=True)
    if dirty:
        raise RuntimeError("Refusing to bind firmware to a commit with modified tracked sources")
    output = args.output.resolve()
    output.mkdir(parents=True, exist_ok=True)
    manifest = {"schema": 1, "source_commit": commit, "source_tree": tree,
                "disposition": "Experimental / Draft / HOLD", "target": "Waveshare ESP32-S3-Matrix",
                "physical_execution": "Not performed by packaging or CI", "files": []}
    files = []
    for variant in ("esp32s3", "esp32s3_bringup"):
        directory = ROOT / ".pio/build" / variant
        for required in ("firmware.bin", "firmware.elf", "bootloader.bin", "partitions.bin"):
            if not (directory / required).is_file():
                raise FileNotFoundError(directory / required)
        for name in ("firmware.bin", "firmware.elf", "firmware.map", "bootloader.bin", "partitions.bin"):
            path = directory / name
            if path.is_file():
                relative = variant + "/" + name
                files.append((path, relative))
                manifest["files"].append({"path": relative, "bytes": path.stat().st_size,
                                           "sha256": hashlib.sha256(path.read_bytes()).hexdigest()})
    for relative in ("platformio.ini", "requirements-dev.txt", "docs/hardware/BOARD_PROFILE.md",
                     "docs/hardware/POWER_POLICY.md"):
        files.append((ROOT / relative, "source-profile/" + relative))
    archive = output / ("ESPsand-firmware-" + commit[:12] + ".zip")
    text = json.dumps(manifest, indent=2) + "\n"
    with zipfile.ZipFile(archive, "w", zipfile.ZIP_DEFLATED) as package:
        for path, name in files:
            package.write(path, name)
        package.writestr("MANIFEST.json", text)
        package.writestr("README.txt", (
            "ESPsand Living Microcosms Renaissance 002\nExperimental / Draft / HOLD\n\n"
            "Source commit: " + commit + "\nSource tree: " + tree + "\n\n"
            "esp32s3 is the 20-scene product. esp32s3_bringup is the isolated board diagnostic.\n"
            "These are compiled artifacts, not evidence of a physical flash or board soak.\n"
            "No program in this archive automatically flashes a device.\n"
            "Use the documented PlatformIO upload procedure from the exact source revision\n"
            "and the correct owner-selected serial port. Preserve the FH4R2 profile and\n"
            "central output limiter. The 4096-unit code budget is not a measured mA rating.\n"
        ))
    (output / "firmware-manifest.json").write_text(text, encoding="utf-8")
    digest = hashlib.sha256(archive.read_bytes()).hexdigest()
    (output / (archive.name + ".sha256")).write_text(digest + "  " + archive.name + "\n", encoding="utf-8")
    print(json.dumps({"archive": str(archive), "sha256": digest, "source_commit": commit,
                      "source_tree": tree, "files": manifest["files"]}, indent=2))


if __name__ == "__main__":
    main()
