import tempfile
import unittest
from pathlib import Path

import hinge


class Hinge(unittest.TestCase):
    def test_discovery(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            device = root / "iio:device0"
            device.mkdir()
            for i, name in enumerate(["screen", "hinge", "keyboard"]):
                (device / f"in_angl{i}_label").write_text(name)
                (device / f"in_angl{i}_raw").write_text("90")
            self.assertEqual(hinge.discover(root), device / "in_angl1_raw")
            (device / "in_angl0_label").write_text("hinge")
            self.assertIsNone(hinge.discover(root))

    def test_hysteresis(self):
        def state(x, old):
            return hinge.classify(x, (20, 170, 340), old, 3)
        self.assertEqual(state(169, "FLAT"), "FLAT")
        self.assertEqual(state(171, "HALF_OPENED"), "HALF_OPENED")
        self.assertEqual(state(21, "reset"), "reset")
        for x in [19, 340, float("nan")]:
            self.assertEqual(state(x, "FLAT"), "reset")

    def test_sequence(self):
        with tempfile.TemporaryDirectory() as tmp:
            channel = Path(tmp) / "raw"
            channel.write_text("0")
            samples = iter(["90", "91", "180", "bad", "90", "350"])
            def update(_delay):
                channel.write_text(next(samples))
            events = []
            args = hinge.options(["VERTICAL", "1500", "1440", "720", "780",
                                  "--limits", "20", "170", "340", "--channel", str(channel)])
            with self.assertRaises(StopIteration):
                hinge.run(args, sleep=update, publish=lambda cmd, check: events.append(cmd[1:]))
            self.assertEqual([e[-1] for e in events],
                             ["reset", "HALF_OPENED", "FLAT", "reset", "HALF_OPENED", "reset", "reset"])
            self.assertEqual(events[1][:-1], ["VERTICAL", "1500", "1440", "720", "780"])


if __name__ == "__main__":
    unittest.main()
