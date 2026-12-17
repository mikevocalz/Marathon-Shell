"""Verify the R1 simulator environment and read-only Android probe."""
import os
from pathlib import Path
import runpy
import socket
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[2]
inspect_r1 = runpy.run_path(str(ROOT / "devices/rabbit/r1/probe.py"))["inspect"]


class RabbitPreview(unittest.TestCase):
    def test_wrapper(self):
        with tempfile.TemporaryDirectory() as tmp:
            scripts = Path(tmp) / "scripts"
            (scripts / "qemu").mkdir(parents=True)
            wrapper = scripts / "qemu/rabbit-r1.sh"
            wrapper.write_bytes((ROOT / "scripts/qemu/rabbit-r1.sh").read_bytes())
            (scripts / "build-qemu-image.sh").write_text(
                'echo "$MARATHON_QEMU_WIDTH $MARATHON_QEMU_HEIGHT $MARATHON_QEMU_R1 '
                '${MARATHON_QEMU_DUO:-0} $1"\n')
            result = subprocess.check_output(["bash", wrapper, "--boot-only"], text=True,
                                             env=dict(os.environ, MARATHON_QEMU_DUO="1"))
            self.assertEqual(result.strip(), "480 640 1 0 --boot-only")

            landscape = subprocess.check_output(["bash", wrapper, "--landscape", "--boot-only"], text=True)
            self.assertEqual(landscape.strip(), "640 480 1 0 --boot-only")

            portrait = subprocess.check_output(["bash", wrapper, "--portrait", "--boot-only"], text=True)
            self.assertEqual(portrait.strip(), "480 640 1 0 --boot-only")

    def test_nested_session(self):
        session = ROOT / "platforms/rabbit-r1/config/marathon-shell-session"
        with tempfile.TemporaryDirectory() as tmp:
            binary = Path(tmp) / "marathon-shell-bin"
            binary.write_text('#!/bin/sh\necho "$MARATHON_DEVICE_ID $MARATHON_FORCE_DPI '
                              '$QT_QPA_PLATFORM $WAYLAND_DISPLAY $MARATHON_WL_SOCKET_NAME $1"\n')
            binary.chmod(0o755)
            env = dict(PATH=tmp + os.pathsep + os.defpath, XDG_RUNTIME_DIR=tmp, WAYLAND_DISPLAY="wayland-2")
            def start():
                return subprocess.run([str(session)], env=env, text=True, capture_output=True)
            self.assertNotEqual(start().returncode, 0)
            with socket.socket(socket.AF_UNIX) as host:
                host.bind(tmp + "/wayland-2")
                result = start()
                self.assertEqual(result.returncode, 0, result.stderr)
                self.assertEqual(result.stdout.strip(),
                                 "rabbit-r1 180 wayland wayland-2 marathon-r1-0 --rabbit-nested")
                (Path(tmp) / "marathon-r1-0").touch()
                self.assertNotEqual(start().returncode, 0)

    def test_identity_guard(self):
        calls = []

        def other(*args):
            calls.append(args)
            return "unknown"

        with self.assertRaises(ValueError):
            inspect_r1(other)
        self.assertEqual(calls, [("getprop", "ro.board.platform"), ("getprop", "ro.product.device")])

    def test_report_filters_inputs(self):
        values = {"ro.board.platform": "mt6765", "ro.product.device": "r1",
                  "/proc/bus/input/devices": 'N: Name="och1970_holl_key"\nU: Uniq=private'}

        def read(command, arg):
            self.assertIn(command, ["getprop", "wm", "cat"])
            return values.get(arg, "")

        report = inspect_r1(read)
        self.assertTrue(report["wheel_listed"])
        self.assertNotIn("private", str(report))


if __name__ == "__main__":
    unittest.main()
