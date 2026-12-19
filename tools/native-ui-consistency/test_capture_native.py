#!/usr/bin/env python3
"""Scale and size-class rules of the form-factor captures."""

from pathlib import Path
import tempfile
import unittest

import capture_native as cap


def device_toml(directory, display):
    path = Path(directory) / "device.toml"
    lines = ["schema = 1", "[display]"] + [f"{key} = {value}" for key, value in display.items()]
    path.write_text("\n".join(lines) + "\n", encoding="utf-8")
    return path


class SizeClass(unittest.TestCase):
    def test_class_comes_from_scaled_units_not_pixels(self):
        # 720 px at 240 dpi is 480 units: a compact window, not medium.
        self.assertEqual(cap.size_class(720, 240), "compact")
        # 1280 px at the 160-dpi reference is 1280 units.
        self.assertEqual(cap.size_class(1280, 160), "large")

    def test_breakpoints_are_600_840_1200_units(self):
        self.assertEqual(cap.size_class(599, 160), "compact")
        self.assertEqual(cap.size_class(600, 160), "medium")
        self.assertEqual(cap.size_class(839, 160), "medium")
        self.assertEqual(cap.size_class(840, 160), "expanded")
        self.assertEqual(cap.size_class(1199, 160), "expanded")
        self.assertEqual(cap.size_class(1200, 160), "large")
        # The same width in units at a denser panel.
        self.assertEqual(cap.size_class(1200, 320), "medium")

    def test_units_use_the_shell_scale_factor(self):
        self.assertEqual(cap.scale_factor(240), 1.5)
        self.assertEqual(cap.units(720, 240), 480)


class PixelRatio(unittest.TestCase):
    def test_keel_ratio_is_dpi_over_320(self):
        # crates/marathon-shell-native/src/ambience.rs set_scale.
        self.assertEqual(cap.keel_pixel_ratio(240), 0.75)
        self.assertEqual(cap.keel_pixel_ratio(254), 254 / 320)
        self.assertEqual(cap.keel_pixel_ratio(160), 0.5)

    def test_scale_dpi_from_device_toml(self):
        with tempfile.TemporaryDirectory() as tmp:
            path = device_toml(tmp, {"width": 720, "height": 720, "scale_dpi": 254})
            dpi, source = cap.size_dpi(str(path))
        self.assertEqual(dpi, 254)
        self.assertIn("display.scale_dpi", source)

    def test_panel_ppi_when_device_toml_has_no_scale_dpi(self):
        # The shell then takes Qt's physical dpi, which the panel geometry gives.
        with tempfile.TemporaryDirectory() as tmp:
            path = device_toml(tmp, {"width": 1080, "height": 2280, "diagonal_in": 6.28})
            dpi, source = cap.size_dpi(str(path))
        self.assertAlmostEqual(dpi, 401.7, places=1)
        self.assertIn("diagonal_in", source)

    def test_sizes_without_a_device_use_the_shell_default(self):
        dpi, source = cap.size_dpi("--tablet-preview")
        self.assertEqual(dpi, cap.DEFAULT_DPI)
        self.assertEqual(dpi, 160)
        self.assertIn("ADAPTIVE_SHELL.md", source)

    def test_every_device_profile_reads_its_device_toml(self):
        expected = {("F2", "q25"): 240, ("F2", "cm5"): 254, ("F3", "librem5"): 287}
        for (profile, label), dpi in expected.items():
            size = next(s for s in cap.profile_record(profile)["sizes"] if s["label"] == label)
            self.assertEqual(size["dpi"], dpi)
            self.assertEqual(size["keel_pixel_ratio"], dpi / 320)

    def test_profile_record_keeps_px_and_units(self):
        q25 = cap.profile_record("F2")["sizes"][0]
        self.assertEqual((q25["width_px"], q25["height_px"]), (720, 720))
        self.assertEqual((q25["width_units"], q25["height_units"]), (480, 480))
        self.assertEqual(q25["size_class"], "compact")
        oneplus = cap.profile_record("F3")["sizes"][1]
        self.assertEqual(oneplus["size_class"], "compact")
        tablet = cap.profile_record("F4")["sizes"][0]
        self.assertEqual((tablet["dpi"], tablet["size_class"]), (160, "large"))

    def test_square_phones_render_at_different_ratios(self):
        sizes = cap.profile_record("F2")["sizes"]
        self.assertNotEqual(sizes[0]["keel_pixel_ratio"], sizes[1]["keel_pixel_ratio"])


if __name__ == "__main__":
    unittest.main()
