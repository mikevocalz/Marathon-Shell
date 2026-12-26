#!/usr/bin/env python3
"""The Surface Duo's device package: its firmware reader, against a made-up
phone, its hinge service, against a made-up sensor processor, and its session
script. No real firmware is in here."""
import importlib.machinery
import importlib.util
import json
import os
import struct
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock

REPO = Path(__file__).resolve().parents[2]
PACKAGE = REPO / "packaging/packages/device-microsoft-epsilon-marathon"
os.environ["DUO_PYTHON"] = str(PACKAGE)
os.environ["MARATHON_PYTHON"] = str(REPO / "packaging/packages/marathon-phone")
sys.dont_write_bytecode = True


def load(name):
    loader = importlib.machinery.SourceFileLoader(name.replace("-", "_").removesuffix(".py"), str(PACKAGE / name))
    module = importlib.util.module_from_spec(importlib.util.spec_from_loader(loader.name, loader))
    loader.exec_module(module)
    return module


firmware, hinge, imx351, ssc = load("duo-firmware"), load("duo-hinge"), load("duo_imx351.py"), load("duo_ssc.py")


def register_list(registers):
    """REGISTERS as the vendor's camera module lays a list out."""
    out = b""
    for i, (address, _) in enumerate(registers):
        entry = [address, 1, 3 * i, 2, 1, 0, 0, 3 * i + 1, 0, 3 * i + 2]
        out += struct.pack("<10Q", *entry)[:64 if i == len(registers) - 1 else 80]
    return out + b"".join(struct.pack("<2Q", value, 0) for _, value in registers)


def camera_module():
    common = [(0x0101, 0)] + [(0x3000 + i, i) for i in range(120)]
    data = b"\x7fELF" + bytes(60) + register_list(common)
    for width, height in imx351.MODES:
        lines = imx351.FPS_30_LINES.get((width, height), 3000)
        mode = [(0x0112, 0x0A), (0x0340, lines >> 8), (0x0341, lines & 255), (0x034C, width >> 8), (0x034D, width & 255),
                (0x034E, height >> 8), (0x034F, height & 255), (0x0100, 1)]
        data += bytes(40) + register_list(mode + [(0x4000 + i, 1) for i in range(110)] + [(0x4000, 0)])
    return data


class Camera(unittest.TestCase):
    def test_tables(self):
        out = imx351.convert(camera_module())
        self.assertEqual(out[:8], b"IMX351R1")
        at, counts = 8, []
        while at < len(out):
            count = struct.unpack_from(">H", out, at)[0]
            table = dict(struct.unpack_from(">HB", out, at + 2 + 3 * i) for i in range(count))
            self.assertNotIn(0x0100, table)
            if counts:
                self.assertEqual(table[0x4000], 1)
            counts.append(count)
            at += 2 + 3 * count
        self.assertEqual(len(counts), 1 + len(imx351.MODES))

    def test_another_file(self):
        with self.assertRaises(ValueError):
            imx351.convert(bytes(4096))


class Firmware(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.at = Path(tmp.name)
        for name in ("UPDATES", "RUN", "SOC", "TQFTP"):
            path = self.at / name.lower()
            path.mkdir()
            patch = mock.patch.object(firmware, name, path)
            patch.start()
            self.addCleanup(patch.stop)
        for name in ("soc_id", "revision"):
            (firmware.SOC / name).write_text("339\n")
        self.said = []
        patch = mock.patch.object(firmware, "say", lambda level, text: self.said.append(text))
        patch.start()
        self.addCleanup(patch.stop)

    def files(self, root, **contents):
        for name, content in contents.items():
            path = self.at / root / name.replace("__", "/")
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_bytes(content)
        return self.at / root

    def test_modem(self):
        modem = self.at / "modem"
        (modem / "image").mkdir(parents=True)
        for name in ("modem.mdt", "adsp.b00", "wlanmdsp.mbn", "bdwlan.bin"):
            (modem / "image" / name).write_bytes(name.encode())
        firmware.modem_files(modem)
        firmware.modem_files(modem)
        self.assertEqual((firmware.UPDATES / "qcom/sm8150/microsoft/wlanmdsp.mbn").read_bytes(), b"wlanmdsp.mbn")
        self.assertEqual((firmware.UPDATES / "ath10k/WCN3990/hw1.0/board.bin").read_bytes(), b"bdwlan.bin")
        self.assertFalse((firmware.UPDATES / "ath10k/WCN3990/hw1.0/board-2.bin").read_bytes().startswith(b"QCA-ATH10K-BOARD"))

    def test_vendor_goes_on_without_a_part(self):
        root = self.at / "vendor"
        (root / "firmware").mkdir(parents=True)
        (root / "lib64/camera").mkdir(parents=True)
        for name in ("a630_sqe.fw", "a640_zap.mdt", "ipa_fws.mdt"):
            (root / "firmware" / name).write_bytes(b"x")
        (root / "lib64/camera/com.qti.sensormodule.sony_imx351.bin").write_bytes(camera_module())
        with mock.patch.object(firmware, "TUNING", "/bin/false"):
            firmware.vendor_files(root)
        self.assertTrue((firmware.UPDATES / "qcom/a640_zap.mdt").exists())
        self.assertTrue((firmware.UPDATES / "qcom/sm8150/ipa_fws.mdt").exists())
        self.assertTrue((firmware.UPDATES / "sony/imx351.bin").read_bytes().startswith(b"IMX351R1"))
        self.assertEqual(len([s for s in self.said if "a640_gmu.bin" in s or "speaker" in s]), 2)

    def test_sensors(self):
        config = self.at / "vendor/etc/sensors/config"
        config.mkdir(parents=True)
        (config / "surfaceduo_txc_0.json").write_text('{"ro.build.version.release": [ "11" ], "x": 1}')
        (config / "surfaceduo_txc_0_a12.json").write_text("{}")
        (self.at / "vendor/etc/sensors/sns_reg_config").write_text("config")
        registry = self.at / "persist/sensors/registry/registry"
        registry.mkdir(parents=True)
        (registry / "calibration").write_text("mine")
        (self.at / "dsp/sdsp").mkdir(parents=True)
        for _ in range(2):
            firmware.sensor_files(self.at / "vendor", self.at / "dsp", self.at / "persist")
        made = firmware.RUN / "sensors"
        self.assertEqual(json.loads((made / "sensors/config/surfaceduo_txc_0.json").read_text()), {"soc_id": ["339"], "x": 1})
        self.assertFalse((made / "sensors/config/surfaceduo_txc_0_a12.json").exists())
        self.assertEqual((made / "sensors/sns_reg.conf").read_text(), "config")
        self.assertEqual((made / "socinfo/platform_subtype").read_text(), "MP_A\n")
        (made / "sensors/registry/calibration").write_text("the processor's")
        self.assertEqual((registry / "calibration").read_text(), "mine")

    def test_addresses(self):
        persist = self.at / "persist"
        (persist / "bluetooth").mkdir(parents=True)
        self.assertIsNone(firmware.wlan_address(persist))
        self.assertIsNone(firmware.bluetooth_address(persist))
        (persist / "wlan_mac.bin").write_text("Intf0MacAddress=0250F2ABCDEF\nIntf1MacAddress=0250F2ABCDF0\nEND\n")
        (persist / "bluetooth/.bt_nv.bin").write_bytes(b"\x01\x01\x06\xef\xcd\xab\xf2\x50\x02")
        self.assertEqual(firmware.wlan_address(persist), "02:50:f2:ab:cd:ef")
        self.assertEqual(firmware.bluetooth_address(persist), "02:50:F2:AB:CD:EF")
        (persist / "wlan_mac.bin").write_text("Intf0MacAddress=000000000000\n")
        self.assertIsNone(firmware.wlan_address(persist))
        firmware.private("wlan-address", "secret")
        self.assertEqual((firmware.RUN / "wlan-address").stat().st_mode & 0o777, 0o600)
        self.assertFalse([s for s in self.said if "secret" in s])

    def test_slot(self):
        self.assertEqual(firmware.slot("a androidboot.slot_suffix=_b c"), "b")
        self.assertEqual(firmware.slot(""), "a")

    def test_only_read_only_mounts(self):
        with mock.patch.object(firmware.subprocess, "run") as run:
            run.return_value.returncode = 0
            firmware.mount("/dev/x", "persist", "ext4", "noload")
        self.assertEqual(run.call_args.args[0][:5], ["mount", "-t", "ext4", "-o", "ro,nodev,nosuid,noexec,noload"])


    def test_a_vendor_partition_that_does_not_map(self):
        with mock.patch.object(firmware.marathon_lp, "partitions", return_value={"vendor_a": [(0, 512)]}), \
                mock.patch.object(firmware.subprocess, "run") as run:
            run.return_value.returncode = 1
            run.return_value.stderr = "no"
            self.assertIsNone(firmware.vendor("a"))
        self.assertIn(["dmsetup", "create", "--readonly", "duo-vendor"], [c.args[0] for c in run.call_args_list])
        with mock.patch.object(firmware.marathon_lp, "partitions", side_effect=struct.error("short")), \
                mock.patch.object(firmware.subprocess, "run"):
            self.assertIsNone(firmware.vendor("a"))


class Writes(unittest.TestCase):
    """What keeps Marathon from the phone's storage."""

    def test_the_modems_writes_stay_in_memory(self):
        command = (PACKAGE / "duo-rmtfs.conf").read_text().split("ExecStart=")[-1].split()
        self.assertEqual(command, ["/usr/bin/rmtfs", "-r", "-P"])

    def test_internal_disks_become_read_only(self):
        rule = (PACKAGE / "59-duo-storage.rules").read_text().splitlines()[-1]
        self.assertIn('KERNEL=="sd*", DRIVERS=="ufshcd-qcom"', rule)
        self.assertIn('RUN+="/usr/libexec/marathon/duo-read-only $devnode"', rule)
        with tempfile.TemporaryDirectory() as tmp:
            (Path(tmp) / "blockdev").write_text(f'#!/bin/sh\necho "$@" > {tmp}/said\n')
            (Path(tmp) / "blockdev").chmod(0o755)
            subprocess.run([PACKAGE / "duo-read-only", "/dev/sda1"], check=True, env={"PATH": f"{tmp}:/bin:/usr/bin"})
            self.assertEqual((Path(tmp) / "said").read_text(), "--setro /dev/sda1\n")


class Processor:
    """A socket with the sensor service behind it."""

    def __init__(self, samples):
        self.samples, self.inbox = samples, []
        self.server = (9, 77)

    def getsockname(self):
        return (1, 5)

    def control(self, kind, service=ssc.SSC_SERVICE):
        self.inbox.append((struct.pack("<5I", kind, service, 0, *self.server), (1, ssc.QRTR_PORT_CTRL)))

    def report(self, suid, message, payload):
        event = ssc.field(1, 5, message) + ssc.field(2, 1, 0) + ssc.field(3, 2, payload)
        body = ssc.field(1, 2, ssc.suid_msg(suid)) + ssc.field(2, 2, event)
        tlv = struct.pack("<BHH", 2, len(body) + 2, len(body)) + body
        self.inbox.append((struct.pack("<BHHH", 4, 0, ssc.SNS_CLIENT_REPORT_IND, len(tlv)) + tlv, self.server))

    def sendto(self, data, to):
        if to[1] == ssc.QRTR_PORT_CTRL:
            return self.control(ssc.QRTR_TYPE_NEW_SERVER)
        request = ssc.parse(data[7 + 5:7 + 5 + struct.unpack_from("<H", data, 7 + 3)[0]])
        suid = tuple(ssc.parse(request[1][0])[n][0] for n in (1, 2))
        if suid == ssc.SUID_LOOKUP:
            wanted = ssc.parse(ssc.parse(request[4][0])[2][0])[1][0]
            found = ssc.field(2, 2, ssc.suid_msg((3, 4))) if wanted == b"hinge_angle" else b""
            self.report(ssc.SUID_LOOKUP, ssc.MSG_SUID_EVENT, ssc.field(1, 2, wanted) + found)
        else:
            for sample in self.samples:
                self.report(suid, ssc.MSG_SENSOR_EVENT, ssc.field(1, 2, struct.pack("<3f", *sample)))
            self.control(ssc.QRTR_TYPE_DEL_SERVER)

    def recvfrom(self, _):
        return self.inbox.pop(0)


class Hinge(unittest.TestCase):
    def reader(self, samples):
        fake = Processor(samples)
        for name, value in (("socket.socket", lambda *a: fake), ("socket.AF_QIPCRTR", 42),
                            ("select.select", lambda r, w, x, t: (r if fake.inbox else [], [], []))):
            target, attribute = name.split(".")
            patch = mock.patch.object(getattr(ssc, target), attribute, value, create=True)
            patch.start()
            self.addCleanup(patch.stop)
        return ssc.SSC()

    def test_angles_until_the_processor_stops(self):
        got = []
        with self.assertRaises(ssc.Gone):
            for sample in self.reader([(0, 1, 2), (178.5, 1, 2)]).on_change("hinge_angle"):
                got.append(sample[0])
        self.assertEqual(got, [0, 178.5])

    def test_no_such_sensor(self):
        with mock.patch.object(ssc.time, "monotonic", side_effect=range(100)), self.assertRaises(ssc.Gone):
            next(self.reader([]).on_change("posture"))

    def test_the_angle_file_and_the_lid(self):
        class Lid:
            closed, log = False, []

            def set(self, closed):
                if closed != self.closed:
                    self.log.append(closed)
                self.closed = closed

        lid = Lid()
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp, "angle")
            hinge.follow(path, lid, [[180.0], [25.0], [19.0], [25.0], [], [float("nan")], [900.0], [31.0], [359.6]])
            self.assertEqual(path.read_text(), "359.6\n")
        self.assertEqual(lid.log, [True, False])


class Session(unittest.TestCase):
    def start(self, touch=("left", "right")):
        with tempfile.TemporaryDirectory() as tmp:
            tmp = Path(tmp)
            text = (PACKAGE / "duo-shell-session").read_text()
            text = text.replace("/dev/input/", f"{tmp}/").replace("exec /usr/bin/marathon-shell-session", "env; exit")
            for i, side in enumerate(touch):
                (tmp / f"event{i}").touch()
                (tmp / f"duo-touch-{side}").symlink_to(tmp / f"event{i}")
            (tmp / "udevadm").write_text("#!/bin/sh\nexit 0\n")
            (tmp / "udevadm").chmod(0o755)
            done = subprocess.run(["sh", "-c", text], capture_output=True, text=True, check=True,
                                  env={"PATH": f"{tmp}:{os.environ['PATH']}", "XDG_RUNTIME_DIR": str(tmp)})
            env = dict(line.split("=", 1) for line in done.stdout.splitlines() if "=" in line)
            return env, json.loads(Path(env["QT_QPA_EGLFS_KMS_CONFIG"]).read_text()), tmp

    def test_each_screen_has_its_own_touch(self):
        env, kms, tmp = self.start()
        right, left = kms["outputs"]
        self.assertEqual((right["name"], right["primary"], right["touchDevice"]), ("DSI2", True, f"{tmp}/event1"))
        self.assertEqual((left["name"], left["touchDevice"]), ("DSI1", f"{tmp}/event0"))
        self.assertEqual(env["MARATHON_COMPANION_SCREEN"], left["name"])

    def test_a_missing_touchscreen(self):
        _, kms, _ = self.start(touch=("right",))
        self.assertNotIn("touchDevice", kms["outputs"][1])


class Geometry(unittest.TestCase):
    def test_the_hinge_the_two_panels_leave(self):
        line = next(x for x in (PACKAGE / "duo-hinge-session.service").read_text().splitlines() if "hinge.py" in x)
        width, height, start, end = map(int, line.split()[2:6])
        self.assertEqual((start, height), (1350, 1800))
        self.assertEqual(width - end, 1350)


if __name__ == "__main__":
    unittest.main()
