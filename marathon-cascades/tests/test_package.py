#!/usr/bin/env python3
"""tools/cascades-package against the descriptor in data/."""
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

HERE = Path(__file__).resolve().parent
TOOL = HERE.parent / "tools/cascades-package"


class Package(unittest.TestCase):
    def run_tool(self, project, out):
        return subprocess.run([sys.executable, TOOL, project, __file__, out], capture_output=True, text=True)

    def test_layout(self):
        with tempfile.TemporaryDirectory() as temporary:
            out = Path(temporary) / "root"
            done = self.run_tool(HERE / "data", out)
            self.assertEqual(done.returncode, 0, done.stderr)
            self.assertTrue((out / "usr/bin/org.example.test").stat().st_mode & 0o111)
            self.assertTrue((out / "usr/share/org.example.test/assets/items.xml").is_file())
            desktop = (out / "usr/share/applications/org.example.test.desktop").read_text()
            for line in ("Name=Test app", "Exec=env CASCADES_THEME=bright org.example.test",
                         "Permissions=Documents;Downloads;Internet;Music;Pictures;Videos",
                         "OrganizationName=org.example", "ApplicationName=test", "X-Marathon-KeelHost=true"):
                self.assertIn(line + "\n", desktop)
            self.assertIn("bbm_connect", done.stderr)
            self.assertNotEqual(self.run_tool(HERE / "data", out).returncode, 0)

    def test_an_id_that_is_not_one(self):
        with tempfile.TemporaryDirectory() as temporary:
            project = Path(temporary) / "app"
            (project / "assets").mkdir(parents=True)
            (project / "bar-descriptor.xml").write_text(
                '<qnx xmlns="http://www.qnx.com/schemas/application/1.0"><id>../../etc/x</id></qnx>')
            self.assertNotEqual(self.run_tool(project, Path(temporary) / "root").returncode, 0)


    def fixture(self, directory, extra="", app_id="org.example.test"):
        project = directory / "app"
        (project / "assets").mkdir(parents=True)
        (project / "bar-descriptor.xml").write_text(
            '<qnx xmlns="http://www.qnx.com/schemas/application/1.0">'
            f'<id>{app_id}</id>{extra}</qnx>')
        return project

    def test_reject_escaped_icon(self):
        for image in ("../outside.png", "/tmp/outside.png"):
            with self.subTest(image=image), tempfile.TemporaryDirectory() as temporary:
                directory = Path(temporary)
                project = self.fixture(directory, f"<icon><image>{image}</image></icon>")
                out = directory / "root"
                self.assertNotEqual(self.run_tool(project, out).returncode, 0)
                self.assertFalse(out.exists())

    def test_reject_asset_and_icon_symlinks(self):
        for relative in ("assets/file", "icon.png"):
            with self.subTest(relative=relative), tempfile.TemporaryDirectory() as temporary:
                directory = Path(temporary)
                outside = directory / "outside.png"
                outside.write_bytes(b"sensitive fixture")
                project = self.fixture(directory, "<icon><image>icon.png</image></icon>")
                (project / relative).symlink_to(outside)
                out = directory / "root"
                self.assertNotEqual(self.run_tool(project, out).returncode, 0)
                self.assertFalse(out.exists())

    def test_reject_invalid_theme_and_empty_domain_component(self):
        for app_id, extra in (("org..test", ""), ("org.example.test",
                '<env var="CASCADES_THEME" value="bright&#10;Exec=other"/>'),
                ("org.example.test", '<env var="CASCADES_THEME" value="bright other"/>')):
            with self.subTest(app_id=app_id, extra=extra), tempfile.TemporaryDirectory() as temporary:
                directory = Path(temporary)
                project = self.fixture(directory, extra, app_id)
                out = directory / "root"
                self.assertNotEqual(self.run_tool(project, out).returncode, 0)
                self.assertFalse(out.exists())

    def test_translated_desktop_values_are_single_line(self):
        with tempfile.TemporaryDirectory() as temporary:
            directory = Path(temporary)
            project = self.fixture(directory, '<name><text>Test&#10;Exec=other</text></name>')
            out = directory / "root"
            self.assertEqual(self.run_tool(project, out).returncode, 0)
            desktop = (out / "usr/share/applications/org.example.test.desktop").read_text()
            self.assertIn("Name=Test Exec=other\n", desktop)
            self.assertEqual(sum(line.startswith("Exec=") for line in desktop.splitlines()), 1)


if __name__ == "__main__":
    unittest.main()
