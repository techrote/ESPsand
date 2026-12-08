#!/usr/bin/env python3
"""Package existing compiled artifacts with exact-source identities; never contacts a board."""
from __future__ import annotations

import argparse
import hashlib
import json
from pathlib import Path
import subprocess
import tempfile
import zipfile

from build_receipt import require_verified_build, source_identity

ROOT = Path(__file__).resolve().parents[1]


def zip_entry(package, name, data):
    # Filesystem timestamps and permissions must not change an otherwise identical
    # verified delivery. The actual verification time remains inside the receipt.
    entry = zipfile.ZipInfo(name, date_time=(1980, 1, 1, 0, 0, 0))
    entry.compress_type = zipfile.ZIP_DEFLATED
    entry.create_system = 3
    entry.external_attr = 0o100644 << 16
    package.writestr(entry, data)


def atomic_text(path, text):
    temporary = None
    try:
        with tempfile.NamedTemporaryFile(mode="w", encoding="utf-8", dir=path.parent,
                                         prefix=path.name + ".", suffix=".tmp", delete=False) as stream:
            temporary = Path(stream.name)
            stream.write(text)
        temporary.replace(path)
    finally:
        if temporary is not None:
            temporary.unlink(missing_ok=True)


def package_verified_build(output=None, root=ROOT):
    root = Path(root)
    receipt = require_verified_build(root)
    # The validated receipt supplies the identity. A fresh HEAD read must never
    # relabel already-verified firmware after a concurrent commit.
    commit = receipt["source"]["commit"]
    tree = receipt["source"]["tree"]
    output = (Path(output) if output is not None else root / ".build/delivery").resolve()
    output.mkdir(parents=True, exist_ok=True)
    manifest = {"schema": 1, "source_commit": commit, "source_tree": tree,
                "disposition": "Experimental / Draft / HOLD", "target": "Waveshare ESP32-S3-Matrix",
                "physical_execution": "Not performed by packaging or CI", "files": []}
    manifest["verification"] = {"checks": receipt["checks"],
                                "verified_at_utc": receipt["verified_at_utc"]}
    files = []
    for verified in receipt["binaries"]:
        # Snapshot each payload once, check that same byte buffer against the
        # receipt, and archive the buffer. ZIP creation never rereads a live path.
        path = root / verified["path"]
        data = path.read_bytes()
        if len(data) != verified["bytes"] or hashlib.sha256(data).hexdigest() != verified["sha256"]:
            raise RuntimeError("Firmware bytes changed after verification while packaging: " + verified["path"])
        relative = Path(verified["path"]).relative_to(".pio/build").as_posix()
        files.append((relative, data))
        manifest["files"].append({"path": relative, "bytes": len(data),
                                  "sha256": verified["sha256"]})
    for relative in ("platformio.ini", "requirements-dev.txt", "docs/hardware/BOARD_PROFILE.md",
                     "docs/hardware/POWER_POLICY.md"):
        data = subprocess.check_output(["git", "show", commit + ":" + relative], cwd=root)
        files.append(("source-profile/" + relative, data))
    files.append(("firmware-build-receipt.json", (json.dumps(receipt, indent=2) + "\n").encode("utf-8")))
    archive = output / ("ESPsand-firmware-" + commit[:12] + ".zip")
    text = json.dumps(manifest, indent=2) + "\n"
    readme = (
            "ESPsand Living Microcosms Renaissance 002\nExperimental / Draft / HOLD\n\n"
            "Source commit: " + commit + "\nSource tree: " + tree + "\n\n"
            "esp32s3 is the 20-scene product. esp32s3_bringup is the isolated board diagnostic.\n"
            "These are compiled artifacts, not evidence of a physical flash or board soak.\n"
            "No program in this archive automatically flashes a device.\n"
            "Use the documented PlatformIO upload procedure from the exact source revision\n"
            "and the correct owner-selected serial port. Preserve the FH4R2 profile and\n"
            "central output limiter. The 4096-unit code budget is not a measured mA rating.\n"
    )
    temporary = None
    try:
        with tempfile.NamedTemporaryFile(dir=output, prefix=archive.name + ".", suffix=".tmp",
                                         delete=False) as stream:
            temporary = Path(stream.name)
        with zipfile.ZipFile(temporary, "w", zipfile.ZIP_DEFLATED, compresslevel=9) as package:
            for name, data in sorted(files):
                zip_entry(package, name, data)
            zip_entry(package, "MANIFEST.json", text.encode("utf-8"))
            zip_entry(package, "README.txt", readme.encode("utf-8"))
        if source_identity(root) != receipt["source"]:
            raise RuntimeError("Sources changed during packaging; rerun verification on one revision")
        if require_verified_build(root) != receipt:
            raise RuntimeError("Verification receipt changed during packaging; rerun on one verified build")
        digest = hashlib.sha256(temporary.read_bytes()).hexdigest()
        temporary.replace(archive)
    finally:
        if temporary is not None:
            temporary.unlink(missing_ok=True)
    atomic_text(output / "firmware-manifest.json", text)
    atomic_text(output / (archive.name + ".sha256"), digest + "  " + archive.name + "\n")
    return {"archive": str(archive), "sha256": digest, "source_commit": commit,
            "source_tree": tree, "files": manifest["files"]}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--output", type=Path, default=ROOT / ".build/delivery")
    args = parser.parse_args()
    print(json.dumps(package_verified_build(args.output), indent=2))


if __name__ == "__main__":
    main()
