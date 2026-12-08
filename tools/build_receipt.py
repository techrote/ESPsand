"""Bind successful verification to its source identity and the actual firmware bytes."""
from __future__ import annotations

import hashlib
import json
import subprocess
from datetime import datetime, timezone
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
RECEIPT = Path(".build/firmware-build-receipt.json")
VARIANTS = ("esp32s3", "esp32s3_bringup")
REQUIRED_FILES = ("firmware.bin", "firmware.elf", "bootloader.bin", "partitions.bin")


def source_identity(root=ROOT):
    def git(*arguments):
        return subprocess.check_output(["git", *arguments], cwd=root)
    status = git("status", "--porcelain", "--untracked-files=all")
    difference = git("diff", "HEAD", "--binary")
    return {"commit": git("rev-parse", "HEAD").decode().strip(),
            "tree": git("rev-parse", "HEAD^{tree}").decode().strip(),
            "dirty": bool(status),
            "status_sha256": hashlib.sha256(status + difference).hexdigest()}


def binary_records(root=ROOT):
    records = []
    for variant in VARIANTS:
        directory = root / ".pio/build" / variant
        for name in REQUIRED_FILES:
            if not (directory / name).is_file():
                raise FileNotFoundError(directory / name)
        for name in (*REQUIRED_FILES, "firmware.map"):
            path = directory / name
            if path.is_file():
                records.append({"path": path.relative_to(root).as_posix(),
                                "bytes": path.stat().st_size,
                                "sha256": hashlib.sha256(path.read_bytes()).hexdigest()})
    return records


def record_verified_build(start_identity, root=ROOT):
    current = source_identity(root)
    if current != start_identity:
        raise RuntimeError("Sources changed during verification; rerun on one source revision")
    receipt = {"schema": 1, "source": current, "binaries": binary_records(root),
               "verified_at_utc": datetime.now(timezone.utc).isoformat(),
               "checks": ["format", "native Unity", "native evaluator",
                          "esp32s3 compile", "esp32s3_bringup compile"]}
    path = root / RECEIPT
    path.parent.mkdir(parents=True, exist_ok=True)
    temporary = path.with_suffix(".tmp")
    temporary.write_text(json.dumps(receipt, indent=2) + "\n", encoding="utf-8")
    temporary.replace(path)
    print("Recorded firmware verification receipt" +
          (" (working sources are dirty; packaging requires a clean rerun)" if current["dirty"] else ""))
    return receipt


def require_verified_build(root=ROOT):
    path = root / RECEIPT
    if not path.is_file():
        raise RuntimeError("No firmware verification receipt; run tools/ci.py on this source first")
    receipt = json.loads(path.read_text(encoding="utf-8"))
    current = source_identity(root)
    if receipt.get("schema") != 1 or current["dirty"] or receipt.get("source") != current:
        raise RuntimeError("Firmware receipt does not match a clean current source; rerun tools/ci.py")
    if receipt.get("binaries") != binary_records(root):
        raise RuntimeError("Firmware bytes changed after verification; rerun tools/ci.py")
    return receipt
