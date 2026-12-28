# SPDX-License-Identifier: Apache-2.0
"""Exercise the composite action's fetch step with a deterministic downloader."""

import hashlib
import os
from pathlib import Path
import subprocess
import tempfile
import unittest


ACTION = Path(__file__).resolve().parents[2] / ".github/actions/build-package/action.yml"
GOOD = b"complete archive"


def fetch_script(action):
    step = action.split("    - name: Fetch the sources\n", 1)[1]
    body = step.split("      run: |\n", 1)[1]
    lines = []
    for line in body.splitlines():
        if line and not line.startswith("        "):
            break
        lines.append(line[8:])
    return "\n".join(lines)


class PackagePrefetchTests(unittest.TestCase):
    def exercise(self, mode, *, pinned=True):
        with tempfile.TemporaryDirectory() as name:
            root = Path(name)
            scripts = root / "scripts"
            scripts.mkdir()
            (scripts / "build-image.sh").write_text(
                "echo 'ignored fixture build-aport-apk.sh'\n"
            )
            recipe = root / "packaging/packages/fixture"
            recipe.mkdir(parents=True)
            digest = hashlib.sha512(GOOD).hexdigest() if pinned else "SKIP"
            (recipe / "APKBUILD").write_text(
                'source="archive.tar::https://example.invalid/file"\n'
                f'sha512sums="{digest}  archive.tar"\n'
            )
            commands = root / "bin"
            commands.mkdir()
            curl = commands / "curl"
            curl.write_text(
                '#!/bin/bash\n'
                'test ! -e "$RUNNER_TEMP/mb/apkwork/distfiles/archive.tar" || exit 99\n'
                'test "$1" = "-sSfL" && test "$2" = "-o" || exit 98\n'
                'case "$MODE" in\n'
                '  partial) printf "incomplete transfer" > "$3"; exit 18 ;;\n'
                '  aborted_good) printf "complete archive" > "$3"; exit 18 ;;\n'
                '  wrong) printf "wrong archive" > "$3" ;;\n'
                '  good) printf "complete archive" > "$3" ;;\n'
                'esac\n'
            )
            sleep = commands / "sleep"
            sleep.write_text("#!/bin/sh\nexit 0\n")
            for tool in (curl, sleep):
                tool.chmod(0o755)
            output = root / "output"
            output.touch()
            env = os.environ | {
                "RUNNER_TEMP": str(root),
                "LABELS": "fixture",
                "DEVICE": "fixture",
                "GITHUB_OUTPUT": str(output),
                "MODE": mode,
                "PATH": f"{commands}:{os.environ['PATH']}",
            }
            result = subprocess.run(
                ["bash", "-eo", "pipefail", "-c", fetch_script(ACTION.read_text())],
                cwd=root, env=env, capture_output=True, text=True, timeout=10,
            )
            dist = root / "mb/apkwork/distfiles"
            contents = {item.name: item.read_bytes() for item in dist.iterdir()}
            return result, contents, output.read_text()

    def test_complete_matching_file_is_published(self):
        result, files, output = self.exercise("good")
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(files, {"archive.tar": GOOD})
        self.assertEqual(output, "dir=/mb/apkwork\n")

    def test_pinned_failures_do_not_reach_package_build(self):
        for mode in ("partial", "aborted_good", "wrong"):
            with self.subTest(mode=mode):
                result, files, output = self.exercise(mode)
                self.assertNotEqual(result.returncode, 0)
                self.assertIn("could not fetch a checksum-verified", result.stdout)
                self.assertEqual(files, {})
                self.assertEqual(output, "")

    def test_unpinned_partial_file_is_not_published(self):
        result, files, output = self.exercise("partial", pinned=False)
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertIn("::warning::", result.stdout)
        self.assertEqual(files, {})
        self.assertEqual(output, "")


if __name__ == "__main__":
    unittest.main()
