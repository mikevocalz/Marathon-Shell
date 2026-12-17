"""Host-side command tests with explicit SSH response fixtures."""

import argparse
from contextlib import redirect_stdout
import io
import json
import os
from pathlib import Path
from tempfile import TemporaryDirectory
from types import SimpleNamespace
import unittest
from unittest.mock import patch

if __package__:
    from . import checks
else:
    import checks


def blocks(*records):
    return json.dumps({"blockdevices": [
        {"pkname": disk, "partlabel": label} for disk, label in records
    ]})


class Diagnostics(unittest.TestCase):
    def invoke(self, command, *outputs):
        parser = argparse.ArgumentParser()
        checks.register(parser.add_subparsers())
        args = parser.parse_args(command)
        replies = iter(outputs)
        self.calls = []

        def remote(script, capture=False):
            self.assertTrue(capture)
            self.calls.append(script)
            return SimpleNamespace(stdout=next(replies))

        args.remote = remote
        with redirect_stdout(io.StringIO()) as out:
            status = args.handler(args)
        self.assertEqual(list(replies), [])
        return status, out.getvalue()

    def test_separate_targets(self):
        self.assertEqual(self.invoke(["recovery"], "QNX")[0], 1)
        self.assertEqual(self.invoke(["momentics"], "Linux")[0], 1)
        self.assertEqual(self.calls, ["uname -s"])

    def test_momentics(self):
        with TemporaryDirectory() as tmp, patch.dict(os.environ, QNX_HOST=tmp, QNX_TARGET=tmp):
            root = Path(tmp)
            for name in ["qde", "usr/bin/qcc.exe" if os.name == "nt" else "usr/bin/qcc",
                         "usr/include/sys/neutrino.h"]:
                path = root / name
                path.parent.mkdir(parents=True, exist_ok=True)
                path.touch(mode=0o755)
            cmd = ["momentics", "--ide", str(root / "qde")]
            self.assertEqual(self.invoke(cmd, "QNX", "name\n  /usr/sbin/qconn")[0], 0)
            self.assertEqual(self.invoke(cmd, "QNX", "qconn-helper")[0], 1)
            path.unlink()
            self.assertEqual(self.invoke(cmd, "QNX", "qconn")[0], 1)

    def test_incomplete_and_unrelated(self):
        running = [("disk", "marathon_3_root"), ("disk", "marathon_3_boot")]
        for extra in [
            [("disk", "_empty")],
            [("disk", "marathon_2_boot"), ("disk2", "marathon_2_root")],
            [("disk", "marathon_2_boot"), ("disk", "marathon_1_root")],
            [("disk", "duranium_2_usr"), ("disk", "duranium_2_vty")],
        ]:
            self.assertEqual(list(checks.paired_images(blocks(*running, *extra), "3")), [])

    def test_layouts(self):
        for family, parts in checks._LAYOUTS.items():
            data = blocks(*[("disk", f"{family}_{version}_{part}")
                            for version in ("2", "3") for part in parts])
            status, output = self.invoke(["recovery"], "Linux", "marathon",
                                         'IMAGE_VERSION="3"', data, "")
            self.assertEqual(status, 0)
            self.assertIn("  2", output)

    def test_untrusted_metadata(self):
        self.assertEqual(self.invoke(["recovery"], "Linux", "marathon",
                                     "IMAGE_VERSION=$(id)")[0], 1)
        self.assertTrue(all("$(id)" not in script for script in self.calls))
        self.assertEqual(self.invoke(["recovery"], "Linux", "marathon",
                                     "IMAGE_VERSION=2", "broken", "")[0], 1)

    def test_q25(self):
        status, output = self.invoke(["recovery"], "Linux", "marathon",
                                     "IMAGE_VERSION=2", "", '"id":"marathon-q25-a-fallback.conf"')
        self.assertEqual(status, 0)
        self.assertIn("may already be active", output)


if __name__ == "__main__":
    unittest.main()
