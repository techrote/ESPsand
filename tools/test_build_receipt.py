#!/usr/bin/env python3
"""Ensure artifact delivery rejects stale-source and altered-binary provenance."""
from __future__ import annotations

import subprocess
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch
import hashlib
import json
import zipfile

from build_receipt import REQUIRED_FILES, VARIANTS, record_verified_build, require_verified_build, source_identity
from package_firmware import package_verified_build


class BuildReceiptTests(unittest.TestCase):
    def setUp(self):
        self.temporary = tempfile.TemporaryDirectory(prefix="espsand-receipt-")
        self.root = Path(self.temporary.name)
        self.git("init", "--quiet")
        self.git("config", "user.email", "fixture@example.invalid")
        self.git("config", "user.name", "Local test fixture")
        (self.root / ".gitignore").write_text(".pio/\n.build/\n")
        (self.root / "source.cpp").write_text("int version = 1;\n")
        for relative in ("platformio.ini", "requirements-dev.txt", "docs/hardware/BOARD_PROFILE.md",
                         "docs/hardware/POWER_POLICY.md"):
            path = self.root / relative
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_text("Committed fixture profile: " + relative + "\n")
        self.git("add", ".gitignore", "source.cpp", "platformio.ini", "requirements-dev.txt", "docs")
        self.git("commit", "--quiet", "-m", "Fixture source")
        for variant in VARIANTS:
            directory = self.root / ".pio/build" / variant
            directory.mkdir(parents=True)
            for name in REQUIRED_FILES:
                (directory / name).write_bytes((variant + name).encode())
        record_verified_build(source_identity(self.root), self.root)

    def tearDown(self):
        self.temporary.cleanup()

    def git(self, *args):
        subprocess.run(["git", *args], cwd=self.root, check=True, stdout=subprocess.PIPE,
                       stderr=subprocess.PIPE)

    def test_only_recorded_bytes_and_source_are_accepted(self):
        self.assertEqual(8, len(require_verified_build(self.root)["binaries"]))
        path = self.root / ".pio/build/esp32s3/firmware.bin"
        path.write_bytes(b"different firmware")
        with self.assertRaisesRegex(RuntimeError, "bytes changed"):
            require_verified_build(self.root)

    def test_committing_new_source_cannot_relabel_old_firmware(self):
        (self.root / "source.cpp").write_text("int version = 2;\n")
        self.git("add", "source.cpp")
        self.git("commit", "--quiet", "-m", "Changed source without rebuilding")
        with self.assertRaisesRegex(RuntimeError, "current source"):
            require_verified_build(self.root)

    def test_uncommitted_or_mid_run_changes_do_not_claim_clean_provenance(self):
        original = source_identity(self.root)
        (self.root / "source.cpp").write_text("int version = 3;\n")
        with self.assertRaisesRegex(RuntimeError, "Sources changed"):
            record_verified_build(original, self.root)
        record_verified_build(source_identity(self.root), self.root)
        with self.assertRaisesRegex(RuntimeError, "current source"):
            require_verified_build(self.root)

    def test_post_check_firmware_change_cannot_enter_a_verified_archive(self):
        def verify_then_change(root):
            receipt = require_verified_build(root)
            (root / ".pio/build/esp32s3/firmware.bin").write_bytes(b"unverified late firmware")
            return receipt

        with patch("package_firmware.require_verified_build", side_effect=verify_then_change):
            with self.assertRaisesRegex(RuntimeError, "bytes changed after verification"):
                package_verified_build(root=self.root)
        self.assertEqual([], list((self.root / ".build/delivery").glob("*.zip")))
        self.assertEqual([], list((self.root / ".build/delivery").glob("*.tmp")))

    def test_post_check_commit_cannot_relabel_or_publish_verified_bytes(self):
        def verify_then_commit(root):
            receipt = require_verified_build(root)
            (root / "source.cpp").write_text("int version = 4;\n")
            self.git("add", "source.cpp")
            self.git("commit", "--quiet", "-m", "Committed during packaging, without rebuild")
            return receipt

        with patch("package_firmware.require_verified_build", side_effect=verify_then_commit):
            with self.assertRaisesRegex(RuntimeError, "Sources changed during packaging"):
                package_verified_build(root=self.root)
        self.assertEqual([], list((self.root / ".build/delivery").glob("*.zip")))
        self.assertEqual([], list((self.root / ".build/delivery").glob("*.tmp")))

    def test_successful_archive_matches_receipt_and_has_stable_bytes(self):
        first = package_verified_build(root=self.root)
        archive = Path(first["archive"])
        before = archive.read_bytes()
        second = package_verified_build(root=self.root)
        self.assertEqual(first["sha256"], second["sha256"])
        self.assertEqual(before, archive.read_bytes())
        with zipfile.ZipFile(archive) as package:
            manifest = json.loads(package.read("MANIFEST.json"))
            receipt = json.loads(package.read("firmware-build-receipt.json"))
            self.assertEqual(receipt["source"]["commit"], manifest["source_commit"])
            self.assertEqual(receipt["source"]["tree"], manifest["source_tree"])
            for verified in receipt["binaries"]:
                name = Path(verified["path"]).relative_to(".pio/build").as_posix()
                data = package.read(name)
                self.assertEqual(verified["bytes"], len(data))
                self.assertEqual(verified["sha256"], hashlib.sha256(data).hexdigest())
            self.assertEqual((self.root / "platformio.ini").read_bytes(),
                             package.read("source-profile/platformio.ini"))


if __name__ == "__main__":
    unittest.main(verbosity=2)
