"""Exercise the SSH transport boundary without a network, device or credentials."""
import argparse
from contextlib import redirect_stderr, redirect_stdout
from io import StringIO
import os
from pathlib import Path
import subprocess
import tempfile
import unittest
from unittest.mock import patch

import mdb


class Bridge(unittest.TestCase):
    def setUp(self):
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.root = Path(folder.name)
        self.script("ssh", """
for last do :; done
printf '%s\n' "$@" > "$LOG/ssh.txt"
case "$last" in
    'sh -c '*) exec sh -c "$last" ;;
    *) exit 0 ;;
esac
""")
        self.script("id", "echo 1000")
        self.script("marathon-shell-bin", "exit 91")
        self.script("busctl", """printf '%s\n' "$@" > "$LOG/bus"; echo "b ${LAUNCH:-true}" """)
        self.script("journalctl", r"""printf 'secret\nNotes: Ready\033[20G\n' """)
        self.script("marathon-dev", """
test -z "${MARATHON_ALLOW_UNSIGNED:-}" || exit 98
test "$#" = 2 || exit 97
printf '%s\n' "$1" >> "$LOG/operations"
printf '%s' "$2" > "$LOG/staged"
cmp "$2" "$LOG/expected" || exit 96
cmp "$2.minisig" "$LOG/expected.minisig" || exit 95
exit "${VERIFY_STATUS:-0}"
""")
        env = patch.dict(os.environ, LOG=str(self.root), PATH=str(self.root) + os.pathsep + os.defpath,
                         MARATHON_ALLOW_UNSIGNED="1")
        env.start()
        self.addCleanup(env.stop)

    def script(self, name, body):
        script = self.root / name
        script.write_text("#!/bin/sh\n" + body)
        script.chmod(0o700)

    def cli(self, *args):
        result = subprocess.run(
            [os.sys.executable, str(Path(mdb.__file__)), "user@marathon.local", *args],
            text=True, capture_output=True, timeout=10,
        )
        return result

    def test_diagnostics(self):
        result = self.cli("diagnostics")
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertRegex(result.stdout, r"R1 motor driver: (bound|not detected)")
        self.assertRegex(result.stdout, r"V4L2 video nodes: [0-9]+")

    def test_hosts(self):
        for bad in ("root@host", "-o@host", "x@-V", "user@host;id", "user@host:22",
                    "user@host\n", "user@fe80::1%bad zone", "user@a@b", "user@"):
            with self.assertRaises(argparse.ArgumentTypeError):
                mdb.target(bad)
        for host in ("user@marathon.local", "u@192.0.2.8", "user@fe80::1%en0"):
            self.assertEqual(mdb.target(host), host)

    def test_transport_and_identity(self):
        result = self.cli("status")
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertIn("marathon-dev", result.stdout)
        options = (self.root / "ssh.txt").read_text().splitlines()
        for option in ("StrictHostKeyChecking=yes", "-T", "-a", "-x"):
            self.assertIn(option, options)
        self.assertNotIn("-R", options)
        self.script("id", "echo 0")
        self.assertNotEqual(self.cli("status").returncode, 0)
        (self.root / "marathon-shell-bin").unlink()
        self.script("id", "echo 1000")
        self.assertNotEqual(self.cli("status").returncode, 0)

    def test_launch(self):
        self.assertNotEqual(self.cli("launch", "notes;id").returncode, 0)
        self.assertFalse((self.root / "bus").exists())
        self.assertEqual(self.cli("launch", "notes").returncode, 0)
        self.assertIn("org.marathonos.Shell.Navigation1\nLaunchApp\ns\nnotes", (self.root / "bus").read_text())
        with patch.dict(os.environ, LAUNCH="false"):
            self.assertNotEqual(self.cli("launch", "notes").returncode, 0)

    def test_stream_and_filter(self):
        result = self.cli("logs", "--once", "--match", "notes")
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertIn("Notes: Ready", result.stdout)
        self.assertNotIn("secret", result.stdout)
        self.assertNotIn(chr(27), result.stdout)
        self.assertNotIn("notes", (self.root / "ssh.txt").read_text())
        self.assertNotEqual(self.cli("logs", "--lines", "-1").returncode, 0)

    def test_signed_install_and_cleanup(self):
        package = self.root / "not a command; echo hello.marathon"
        package.write_bytes(bytes(range(256)) * 1024)
        self.assertNotEqual(self.cli("install", str(package)).returncode, 0)
        self.assertFalse((self.root / "ssh.txt").exists())
        signature = Path(str(package) + ".minisig")
        signature.write_bytes(b"signature\n")
        (self.root / "expected").write_bytes(package.read_bytes())
        (self.root / "expected.minisig").write_bytes(signature.read_bytes())
        for status in (1, 0):
            with patch.dict(os.environ, VERIFY_STATUS=str(status)):
                result = self.cli("install", str(package))
            self.assertEqual(result.returncode, status, result.stderr)
            self.assertNotIn(package.name, (self.root / "ssh.txt").read_text())
            operations = self.root / "operations"
            self.assertEqual(operations.read_text().splitlines(), ["verify"] if status else ["verify", "install"])
            self.assertFalse(Path((self.root / "staged").read_text()).parent.exists())
            operations.unlink()

    def test_metro(self):
        with patch.object(mdb, "metro_get", return_value=b"not metro"), redirect_stderr(StringIO()):
            self.assertEqual(mdb.main(["user@host", "metro"]), 1)
        self.assertFalse((self.root / "ssh.txt").exists())
        with patch.object(mdb, "metro_get", side_effect=[b"packager-status:running", b"[{}]"]), redirect_stdout(StringIO()) as out:
            self.assertEqual(mdb.main(["user@host", "metro", "--inspect"]), 0)
        self.assertIn("targets: 1", out.getvalue())
        self.assertFalse((self.root / "ssh.txt").exists())
        with patch.object(mdb, "metro_get", return_value=b"packager-status:running"), redirect_stdout(StringIO()):
            self.assertEqual(mdb.main(["user@host", "metro"]), 0)
        options = (self.root / "ssh.txt").read_text().splitlines()
        self.assertIn("ExitOnForwardFailure=yes", options)
        self.assertIn("127.0.0.1:8081:127.0.0.1:8081", options)
        self.assertIn("-N", options)


if __name__ == "__main__":
    unittest.main()
