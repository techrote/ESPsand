#!/usr/bin/env python3
"""Run the same deterministic checks used by GitHub Actions."""

from __future__ import annotations

import subprocess
import sys
import os
from pathlib import Path

from build_receipt import record_verified_build, source_identity

ROOT = Path(__file__).resolve().parents[1]


def run(label: str, command: list[str]) -> None:
    print(f"\n== {label} ==")
    subprocess.run(command, cwd=ROOT, check=True)


def main() -> int:
    os.environ.setdefault("PLATFORMIO_SETTING_ENABLE_TELEMETRY", "no")
    initial_source = source_identity()
    python = sys.executable
    run("format", [python, "tools/format.py", "--check"])
    run("host tests", [python, "-m", "platformio", "test", "-e", "native"])
    run("native evaluator and replay boundary", [python, "tools/test_preview.py"])
    run("artifact provenance", [python, "tools/test_build_receipt.py"])
    run("ESP32-S3 firmware compile", [python, "-m", "platformio", "run", "-e", "esp32s3"])
    run(
        "ESP32-S3 minimal bringup compile",
        [python, "-m", "platformio", "run", "-e", "esp32s3_bringup"],
    )
    record_verified_build(initial_source)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
