from pathlib import Path
import runpy
import struct
import unittest

client = runpy.run_path(str(Path(__file__).resolve().parents[1] / "tools/r1-console.py"))


class Device:
    bcdDevice, bMaxPacketSize0, bNumConfigurations = 257, 64, 1
    ident, message, last, uptime = client["IDENT"], b"radio", 35, 15

    def ctrl_transfer(self, direction, op, low, high, size, timeout):
        assert direction == 0xc0 and size == 64 and timeout == 750
        seq = low | high << 16
        assert op == (0x54 if seq else 0x53)
        return struct.pack("<II56s", self.last, seq or self.uptime,
                           self.message if seq else self.ident)


class Console(unittest.TestCase):
    def test_follow(self):
        dev = Device()
        state, lines = client["snapshot"](dev)
        self.assertEqual(lines, ["3 older events expired"] + ["radio"] * 32)
        self.assertEqual(client["snapshot"](dev, state)[1], [])
        dev.last, dev.uptime = 1, 1
        self.assertEqual(client["snapshot"](dev, state)[1], ["radio"])
        dev.last = 0x10001
        self.assertEqual(client["read"](dev, dev.last), "radio")

    def test_reject(self):
        dev = Device()
        for devices in ([], [dev, dev]):
            self.assertRaises(ValueError, client["select"], devices)
        dev.message = b"bad\x1b"
        self.assertRaises(ValueError, client["snapshot"], dev)
        dev.ident = b"wrong"
        self.assertRaises(ValueError, client["read"], dev)


if __name__ == "__main__":
    unittest.main()
