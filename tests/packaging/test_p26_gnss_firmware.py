#!/usr/bin/env python3
"""Exercise the P26 extractor with synthetic bytes, never stock firmware."""
import hashlib
import importlib.machinery
import importlib.util
import os
from pathlib import Path
import stat
import tempfile
import unittest
from unittest.mock import patch


EXTRACTOR = (Path(__file__).resolve().parents[2] /
             "packaging/packages/p26-gnss-firmware/p26-gnss-firmware")
loader = importlib.machinery.SourceFileLoader("p26_gnss", str(EXTRACTOR))
spec = importlib.util.spec_from_loader(loader.name, loader)
extractor = importlib.util.module_from_spec(spec)
loader.exec_module(extractor)


class FirmwareExtractionTest(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.root = Path(self.temp.name)
        self.stock = self.root / "libmnl.so"
        self.output = self.root / "firmware" / "dsp.bin"
        self.image = b"synthetic DSP image"
        self.data = b"start" + self.image + b"tail"
        self.stock.write_bytes(self.data)
        digest = hashlib.sha256(self.image).hexdigest()
        known = {hashlib.sha256(self.data).hexdigest(): (5, len(self.image), digest)}
        for key, value in (("LIBMNL", str(self.stock)), ("DST", str(self.output)), ("KNOWN", known)):
            p = patch.object(extractor, key, value)
            p.start()
            self.addCleanup(p.stop)

    def test_private_exact_image(self):
        extractor.main()
        self.assertEqual(self.output.read_bytes(), self.image)
        self.assertEqual(stat.S_IMODE(self.output.stat().st_mode), 0o600)
        self.assertEqual(stat.S_IMODE(self.output.parent.stat().st_mode), 0o700)
        self.assertEqual(list(self.output.parent.iterdir()), [self.output])

    def test_predictable_temp_symlink_not_followed(self):
        self.output.parent.mkdir(mode=0o700)
        unrelated = self.root / "unrelated"
        unrelated.write_bytes(b"leave alone")
        legacy = Path(str(self.output) + ".new")
        legacy.symlink_to(unrelated)
        extractor.main()
        self.assertEqual(unrelated.read_bytes(), b"leave alone")
        self.assertTrue(legacy.is_symlink())
        self.assertEqual(self.output.read_bytes(), self.image)

    def test_reject_symlink_directory(self):
        other = self.root / "other"
        other.mkdir(mode=0o700)
        self.output.parent.symlink_to(other, target_is_directory=True)
        with self.assertRaisesRegex(SystemExit, "unsafe output directory"):
            extractor.main()
        self.assertEqual(list(other.iterdir()), [])

    def test_reject_untrusted_writable_directory(self):
        self.output.parent.mkdir(mode=0o700)
        # Simulate the permission metadata without making any real directory
        # group writable, even briefly.
        info = list(self.output.parent.stat())
        info[0] |= stat.S_IWGRP
        with patch.object(extractor.os, "lstat", return_value=os.stat_result(info)):
            with self.assertRaisesRegex(SystemExit, "unsafe output directory"):
                extractor.main()
        self.assertFalse(self.output.exists())

    def test_unknown_library_does_not_create_file(self):
        self.stock.write_bytes(b"unknown")
        with self.assertRaisesRegex(SystemExit, "unknown libmnl"):
            extractor.main()
        self.assertFalse(self.output.exists())

    def test_wrong_image_digest_does_not_create_file(self):
        extractor.KNOWN[hashlib.sha256(self.data).hexdigest()] = (5, len(self.image), "0" * 64)
        with self.assertRaisesRegex(SystemExit, "checksum mismatch"):
            extractor.main()
        self.assertFalse(self.output.exists())

    def test_failed_atomic_rename_cleans_up(self):
        self.output.parent.mkdir(mode=0o700)
        self.output.write_bytes(b"previous")
        with patch.object(extractor.os, "replace", side_effect=OSError("rename failed")):
            with self.assertRaisesRegex(OSError, "rename failed"):
                extractor.main()
        self.assertEqual(self.output.read_bytes(), b"previous")
        self.assertEqual(list(self.output.parent.iterdir()), [self.output])


if __name__ == "__main__":
    unittest.main()
