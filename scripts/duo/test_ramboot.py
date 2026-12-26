#!/usr/bin/env python3
"""The Surface Duo's boot image, its init's order of steps and the host's
fastboot calls. No phone and no network.

With DUO_KERNEL_ROOT (linux-surface-duo's package tree) the real device tree
is adapted too."""
import gzip
import importlib.util
import os
import re
import shutil
import struct
import subprocess
import tempfile
import unittest
from pathlib import Path

HERE = Path(__file__).resolve().parent
spec = importlib.util.spec_from_file_location("make_boot_image", HERE / "make-boot-image.py")
tool = importlib.util.module_from_spec(spec)
spec.loader.exec_module(tool)

TREE = """/dts-v1/;
/ {
\tmodel = "Microsoft Surface Duo";
\t#address-cells = <0x02>;
\t#size-cells = <0x02>;
\tqcom,msm-id = <0x01 0x02>;
\tchosen {
\t\tframebuffer@80600000 {
\t\t\tcompatible = "simple-framebuffer";
\t\t\treg = <0x00 0x80600000 0x00 0x9450c0>;
\t\t};
\t};
\tmemory@80000000 {
\t\tdevice_type = "memory";
\t\treg = <0x00 0x80000000 0x00 0x00>;
\t};
\tsoc {
\t\tphandle = <0x07>;
\t};
};
"""
# As the phone's own overlay: it names labels of Microsoft's tree.
OVERLAY = """/dts-v1/;
/plugin/;
/ { fragment@0 { target = <&spmi_bus>; __overlay__ { stock; }; };
    fragment@1 { target = <&thermal_zones>; __overlay__ { stock; }; }; };
"""


def kernel(size=50 << 20, magic=b"ARM\x64"):
    image = bytearray(4096)
    struct.pack_into("<Q", image, 16, size)
    image[56:60] = magic
    return bytes(image)


@unittest.skipUnless(shutil.which("dtc"), "needs dtc")
class DeviceTree(unittest.TestCase):
    def adapt(self, dts):
        labels = (HERE / "abl-overlay-labels.txt").read_text().split()
        normal = tool.dtc(tool.dtc(dts, "dts", "dtb"), "dtb", "dts").decode()
        return tool.dtc(tool.adapt(normal, labels).encode(), "dts", "dtb")

    def test_what_abl_wants(self):
        text = tool.dtc(self.adapt(TREE.encode()), "dtb", "dts").decode()
        self.assertIn("\n\tmemory {", text)
        self.assertNotIn("memory@", text)
        self.assertNotIn("simple-framebuffer", text)
        self.assertEqual(re.findall(r"qcom,msm-id = (.*);", text), ["<0x153 0x20000>"])
        self.assertEqual(re.findall(r"qcom,board-id = (.*);", text), ["<0x00 0x00>"])

    @unittest.skipUnless(shutil.which("fdtoverlay"), "needs fdtoverlay")
    def test_the_phones_overlay_applies(self):
        trees = [TREE.encode()]
        root = os.environ.get("DUO_KERNEL_ROOT")
        if root:
            dtb = Path(root, "boot/dtbs/qcom/sm8150-microsoft-surface-duo.dtb").read_bytes()
            trees.append(tool.dtc(dtb, "dtb", "dts"))
        for tree in trees:
            with tempfile.TemporaryDirectory() as tmp:
                Path(tmp, "base").write_bytes(self.adapt(tree))
                Path(tmp, "overlay").write_bytes(tool.dtc(OVERLAY.encode(), "dts", "dtb"))
                subprocess.run(["fdtoverlay", "-i", "base", "-o", "out", "overlay"], cwd=tmp, check=True)
                text = tool.dtc(Path(tmp, "out").read_bytes(), "dtb", "dts").decode()
                self.assertEqual(text.count("\t\t\tstock;"), 2)
                self.assertGreater(text.index("\t\t\tstock;"), text.index("abl-overlay-sink {"))

    def test_a_tree_without_memory_is_refused(self):
        with self.assertRaises(ValueError):
            tool.adapt("/dts-v1/;\n\n/ {\n\tsoc {\n\t};\n};\n", [])


class BootImage(unittest.TestCase):
    def test_layout(self):
        made = tool.image(kernel(), b"R" * 5000, b"D" * 100, "a=1 " + "b" * 600)
        header = struct.unpack_from(tool.HEADER, made)
        self.assertEqual((header[0], header[8], header[9]), (b"ANDROID!", 4096, 2))
        self.assertEqual((header[2], header[4], header[7], header[19]), (0x8000, 0x1000000, 0x100, 0x1F00000))
        at = 4096
        self.assertEqual(gzip.decompress(made[at:at + header[1]]), kernel())
        at += -(-header[1] // 4096) * 4096
        self.assertEqual(made[at:at + header[3]], b"R" * 5000)
        self.assertEqual(made[at + 8192:at + 8192 + header[18]], b"D" * 100)
        self.assertEqual(header[12][:511] + header[14].rstrip(b"\0"), b"a=1 " + b"b" * 600)

    def test_what_abl_refuses(self):
        for args in ((kernel(60 << 20), b"", b"", ""), (kernel(magic=b"MZ\0\0"), b"", b"", ""),
                     (kernel(), bytes(36 << 20), b"", ""), (kernel(), b"", b"", "x" * 1536)):
            with self.assertRaises(ValueError):
                tool.image(*args)


PODMAN = """#!/bin/sh
for a; do case $a in *:/rd) mkdir -p "${a%:/rd}/bin" ;; esac; done
"""


@unittest.skipUnless(shutil.which("dtc") and shutil.which("cpio"), "needs dtc and cpio")
class Builder(unittest.TestCase):
    def line(self, conf=None):
        with tempfile.TemporaryDirectory() as tmp:
            tmp = Path(tmp)
            (tmp / "root/boot/dtbs/qcom").mkdir(parents=True)
            (tmp / "root/boot/vmlinuz").write_bytes(kernel())
            (tmp / "root/boot/dtbs/qcom/sm8150-microsoft-surface-duo.dtb").write_bytes(
                tool.dtc(TREE.encode(), "dts", "dtb"))
            if conf:
                (tmp / "root/usr/lib/kernel-cmdline.d").mkdir(parents=True)
                (tmp / "root/usr/lib/kernel-cmdline.d/50.conf").write_text(conf)
            (tmp / "podman").write_text(PODMAN)
            (tmp / "podman").chmod(0o755)
            subprocess.run([HERE / "build-ramboot.sh", "--shell", tmp / "root", tmp / "out"], check=True,
                           capture_output=True, env={**os.environ, "PODMAN": str(tmp / "podman"), "SSH_KEY": ""})
            header = struct.unpack_from(tool.HEADER, (tmp / "out/boot.img").read_bytes())
            return (header[12].rstrip(b"\0") + header[14].rstrip(b"\0")).decode().split()

    def test_a_kernel_tree_gets_the_devices_command_line(self):
        line = self.line()
        for option in ("console=tty0", "clk_ignore_unused", "pd_ignore_unused", "panic=10", "loglevel=7",
                       "systemd.gpt_auto=0"):
            self.assertIn(option, line)
        self.assertNotIn("quiet", line)

    def test_a_root_has_its_own(self):
        line = self.line("one=1 # why\ntwo\n")
        self.assertEqual(line[:2], ["one=1", "two"])
        self.assertNotIn("clk_ignore_unused", line)


class Init(unittest.TestCase):
    TEXT = (HERE / "init").read_text()

    def test_syntax(self):
        subprocess.run(["sh", "-n", HERE / "init"], check=True)

    def test_the_disks_are_read_only_before_the_root_starts(self):
        self.assertLess(self.TEXT.index("\nprotect\n"), self.TEXT.index("\nusb() {"))
        self.assertLess(self.TEXT.rindex("\nprotect\n"), self.TEXT.index("switch_root /newroot"))

    def test_it_mounts_only_memory(self):
        for line in re.findall(r"^\s*(?:\$B )?mount (?!--move)(.*)$", self.TEXT, re.M):
            self.assertRegex(line, r"^-t (proc|sysfs|devtmpfs|devpts|tmpfs|configfs|squashfs|overlay) ")


FASTBOOT = """#!/bin/sh
echo "$*" >> "$FAKE/calls"
case $1 in
devices) printf 'abc\\tfastboot\\n' ;;
boot) [ ! -e "$FAKE/refuse" ] || exit 1 ;;
getvar) echo "$2: $(cat "$FAKE/$2")" >&2; echo "Finished. Total time: 0.001s" >&2 ;;
esac
"""


class Host(unittest.TestCase):
    def run_it(self, *args, product="surfaceduo", unlocked="yes", spoil=False, refuse=False):
        with tempfile.TemporaryDirectory() as tmp:
            out, fake = Path(tmp, "out"), Path(tmp, "fake")
            out.mkdir(), fake.mkdir()
            (out / "boot.img").write_bytes(b"image")
            sums = subprocess.run(["sha256sum", "boot.img"], cwd=out, capture_output=True, check=True).stdout
            (out / "SHA256SUMS").write_bytes(sums)
            if spoil:
                (out / "boot.img").write_bytes(b"other")
            for name, value in (("product", product), ("unlocked", unlocked), ("current-slot", "b")):
                (fake / name).write_text(value)
            (fake / "fastboot").write_text(FASTBOOT)
            (fake / "fastboot").chmod(0o755)
            if refuse:
                (fake / "refuse").touch()
            env = {k: v for k, v in os.environ.items() if k != "ANDROID_SERIAL"}
            done = subprocess.run([HERE / "run-ramboot.sh", *args, out], capture_output=True, text=True,
                                  env={**env, "FASTBOOT": str(fake / "fastboot"), "FAKE": str(fake)})
            calls = (fake / "calls").read_text().splitlines() if (fake / "calls").exists() else []
        return done, [c for c in calls if not c.startswith(("devices", "getvar"))]

    def test_boots_in_memory_and_nothing_else(self):
        done, calls = self.run_it()
        self.assertEqual(done.returncode, 0, done.stderr)
        self.assertEqual(calls, ["--set-active=a", "boot boot.img"])
        self.assertIn("slot before: b", done.stdout)

    def test_refuses(self):
        for case in ({"product": "surfaceduo2"}, {"product": ""}, {"unlocked": "no"}, {"spoil": True}):
            done, calls = self.run_it(**case)
            self.assertNotEqual(done.returncode, 0, case)
            self.assertEqual(calls, [], case)

    def test_a_refused_image(self):
        done, calls = self.run_it(refuse=True)
        self.assertEqual((done.returncode, len(calls)), (1, 2))
        self.assertIn("it was b", done.stderr)

    def test_a_product_named_by_hand(self):
        done, calls = self.run_it("--product", "MSM8150", product="MSM8150")
        self.assertEqual(done.returncode, 0, done.stderr)
        self.assertEqual(len(calls), 2)

    def test_no_script_here_can_write_to_the_phone(self):
        for path in HERE.iterdir():
            if path.is_file() and path.name != Path(__file__).name:
                self.assertNotRegex(path.read_text(), r"(?i)fastboot\"? +(--\S+ +)*(flash|erase|format|oem|flashing|update)\b",
                                    path.name)


if __name__ == "__main__":
    unittest.main()
