#!/usr/bin/env python3
"""Capture production Qt/Keel app pages with synthetic service fixtures.

This is a visual-review aid, not a screenshot comparison test. It requires the
real Qt Quick Test runner and Keel modules used by the native UI test gate.
Fontconfig must be available; captures use only the repository's production
Source Sans 3 fonts and Sail Sans aliases, checked before every app launch.
The generated harnesses and configuration are temporary; PNGs, runtime logs,
JUnit reports and a provenance manifest are written to --output.
"""

import argparse
import hashlib
import json
import math
import os
from pathlib import Path
import shutil
import struct
import subprocess
import sys
import tempfile
import tomllib
import xml.etree.ElementTree as ET


ROOT = Path(__file__).resolve().parents[2]
TEMPLATES = Path(__file__).with_name("capture_templates")
SCENES = {
    "settings": [
        ("developer-r1-640x480", 640, 480, "R1 landscape with remote access disabled"),
        ("developer-phone-320x640", 320, 640, "Narrow phone"),
        ("developer-tablet-1280x800", 1280, 800, "Wide settings layout"),
        ("developer-input-640x480", 640, 480, "Touch and wheel diagnostics"),
    ],
    "email": [
        ("mail-inbox-320x640", 320, 640, "Inbox with long sender, preview and account context"),
        ("mail-source-720x720", 720, 720, "Keyboard-opened source message, with a duplicate-name decoy"),
    ],
    "phone": [
        ("phone-incoming-320x640", 320, 640, "Incoming call: long identity above fixed native actions"),
        ("phone-contacts-720x720", 720, 720, "Native contacts tab: same names, distinct numbers"),
    ],
    "notes": [
        ("notes-task-large-320x640", 320, 640, "Long task with the native huge text setting"),
        ("notes-workspace-1024x768", 1024, 768, "Task collection and its original note in the wide workspace"),
    ],
    "pilot": [
        ("pilot-main-320x640", 320, 640, "Production MainPage with a source explanation and retained prompt"),
        ("pilot-main-1024x768", 1024, 768, "The same conversation and prompt after widening the native page"),
    ],
}

# Form-factor profiles from the Marathon 2 visual audit (section 5). Sizes come
# from devices/*/device.toml where a device exists. "apps" profiles render every
# selected app scene at each profile size; "r1-shell" runs the QNX R1 shell's
# own self-test with --capture. Cells this harness cannot produce are listed
# with their blocker and written to the manifest as "not captured".
PROFILES = {
    "F1": {"name": "Rabbit R1", "runner": "r1-shell",
           "sizes": [("r1", 480, 640, "platforms/rabbit-r1/qnx")],
           "not_captured": [
               ("reduced motion", "marathon-screen has no reduced-motion setting to select"),
               ("two ambiences", "the R1 shell has no ambience support"),
           ]},
    "F2": {"name": "Square keyboard phone", "runner": "apps",
           "sizes": [("q25", 720, 720, "devices/zinwa/q25/device.toml"),
                     ("cm5", 720, 720, "devices/hackberrypi/cm5/device.toml")],
           "not_captured": [("shell surfaces", "full-shell capture needs the compositor; only app pages run in qmltestrunner")]},
    "F3": {"name": "Tall phone", "runner": "apps",
           "sizes": [("librem5", 720, 1440, "devices/purism/librem5/device.toml"),
                     ("oneplus6", 1080, 2280, "devices/oneplus/enchilada/device.toml")],
           "not_captured": [("shell surfaces", "full-shell capture needs the compositor; only app pages run in qmltestrunner")]},
    "F4": {"name": "Tablet", "runner": "apps",
           "sizes": [("landscape", 1280, 800, "--tablet-preview"),
                     ("portrait", 800, 1280, "--tablet-preview"),
                     ("split", 640, 800, "--tablet-preview narrow split window")],
           "not_captured": [("--tablet-preview shell", "full-shell capture needs the compositor; app pages are rendered at tablet sizes instead")]},
    "F5": {"name": "Foldable", "runner": "apps",
           "sizes": [("open", 884, 844, "--fold-preview"),
                     ("split-keyboard", 634, 784, "--fold-preview"),
                     ("clamshell", 412, 920, "--fold-preview")],
           "not_captured": [("postures F4-F8 keys", "posture keys drive the --fold-preview shell, which needs the compositor"),
                            ("dual screen", "feature/duo-simulator and feature/hinge-layout are not merged into the base")]},
    "F6": {"name": "Desktop window", "runner": "apps",
           "sizes": [("desktop", 1024, 768, "desktop shell"),
                     ("resized", 1366, 700, "freely resized desktop window")],
           "not_captured": [("desktop shell chrome", "full-shell capture needs the compositor; only app pages run in qmltestrunner")]},
}
# The R1 self-test runs once per state. Keel "huge" text maps to SHURI_LARGE.
R1_STATES = [("dark", {"SHURI_APPEARANCE": "night"}),
             ("light", {"SHURI_APPEARANCE": "day"}),
             ("dark-large", {"SHURI_APPEARANCE": "night", "SHURI_LARGE": "1"})]


# The shell's unit: Constants.scaleFactor = dpi / Constants.baseDPI (160), so
# one scaled unit is a dp at 160 dpi (shell/qml/core/Constants.qml). A size with
# no device.toml runs at the 1x scale ADAPTIVE_SHELL.md tries its previews at.
DEFAULT_DPI = 160
DEFAULT_DPI_SOURCE = ("no device.toml: ADAPTIVE_SHELL.md runs the tablet, fold and desktop previews "
                      "at 1x scale, Constants.baseDPI 160")
# Captures without a profile keep Keel's desktop pixelRatio 1, which is dpi 320.
NATIVE_DPI = 320
NATIVE_DPI_SOURCE = "no profile: Keel's desktop default pixelRatio 1, the same as 320 dpi"
# The R1 QNX shell does not load Keel or Constants; it draws in raw px.
R1_DPI_SOURCE = "the R1 QNX shell draws in raw px: scale 1, the same as 160 dpi"


def scale_factor(dpi):
    """Constants.scaleFactor at user scale 1."""
    return dpi / 160


def keel_pixel_ratio(dpi, user_scale=1.0):
    """Keel Theme.pixelRatio the shell publishes: ambience.rs set_scale."""
    return dpi / 160 * user_scale / 2


def units(px, dpi):
    """Shell scaled units (dp) of a pixel length."""
    return px / scale_factor(dpi)


def size_class(width_px, dpi):
    """Window size class of the width in scaled units (Material 3 breakpoints).

    No shell QML defines size classes. The breakpoints are in dp, and the
    shell's dp is px / Constants.scaleFactor. Keel's own unit is half of it
    (pixelRatio is scaleFactor / 2), so px / pixelRatio would double every width.
    """
    width = units(width_px, dpi)
    if width < 600:
        return "compact"
    if width < 840:
        return "medium"
    if width < 1200:
        return "expanded"
    return "large"


def size_dpi(source):
    """The UI dpi a profile size renders at, and where it came from.

    A device.toml gives display.scale_dpi, which profile.force_dpi or the
    greetd MARATHON_FORCE_DPI sets on the device. Without it the shell takes
    Qt's physical dpi (shell/src/managers/screenmetrics.cpp), which is the
    panel's ppi from its size and diagonal.
    """
    path = Path(source)
    if not path.is_absolute():
        path = ROOT / path
    if path.name != "device.toml" or not path.is_file():
        return DEFAULT_DPI, DEFAULT_DPI_SOURCE
    display = tomllib.loads(path.read_text(encoding="utf-8")).get("display", {})
    if "scale_dpi" in display:
        return display["scale_dpi"], f"display.scale_dpi in {source}"
    if {"width", "height", "diagonal_in"} <= display.keys():
        ppi = math.hypot(display["width"], display["height"]) / display["diagonal_in"]
        return ppi, (f"panel ppi from display width, height and diagonal_in in {source}: "
                     "no scale_dpi, so the shell takes Qt's physical dpi")
    return DEFAULT_DPI, f"{source} has no scale_dpi or panel diagonal; {DEFAULT_DPI_SOURCE}"


def size_scale(profile_id, label, width, height, source):
    """Manifest record of one profile size, in px and in scaled units."""
    if PROFILES[profile_id]["runner"] == "r1-shell":
        dpi, dpi_source = DEFAULT_DPI, R1_DPI_SOURCE
    else:
        dpi, dpi_source = size_dpi(source)
    return {"label": label, "source": source,
            "width_px": width, "height_px": height,
            "dpi": dpi, "dpi_source": dpi_source,
            "scale_factor": scale_factor(dpi),
            "width_units": round(units(width, dpi), 1), "height_units": round(units(height, dpi), 1),
            "keel_pixel_ratio": None if PROFILES[profile_id]["runner"] == "r1-shell" else keel_pixel_ratio(dpi),
            "qt_scale_factor": 1, "size_class": size_class(width, dpi)}


def scene_stem(name):
    """mail-inbox-320x640 -> mail-inbox; the size comes from the profile."""
    head, _, tail = name.rpartition("-")
    return head if "x" in tail and tail.replace("x", "").isdigit() else name


HELPERS = """
    Text {
        id: captureFontProbe
        visible: false
        text: "Native capture font"
        textFormat: Text.PlainText
        font.family: Theme.fontFamily
        font.pixelSize: Theme.fontSizeMedium
    }

    function resizeApp(app, w, h) {
        testCase.width = w;
        testCase.height = h;
        testCase.Window.window.width = w;
        testCase.Window.window.height = h;
        app.width = w;
        app.height = h;
        tryCompare(app.contentItem, "width", w);
        tryCompare(app.contentItem, "height", h);
        verify(waitForPolish(testCase.Window.window));
        testCase.Window.window.update();
        verify(waitForRendering(app));
        compare(Theme.fontFamily, "Sail Sans Pro Light");
        compare(captureFontProbe.fontInfo.family, "Source Sans 3");
    }

    // With a profile, each scene is captured at every profile size instead of
    // its native size, then the app returns to the size the template expects.
    readonly property var profileSizes: @PROFILE_SIZES@
    readonly property string profilePrefix: @PROFILE_PREFIX@
    property var profileStems: ({})

    function capture(app, name, w, h) {
        if (profileSizes.length === 0) {
            captureAt(app, name, w, h);
            return;
        }
        let stem = name.replace(/-[0-9]+x[0-9]+$/, "");
        // Two scenes of one app can share a stem (Pilot before and after a
        // resize); number the repeat so neither file overwrites the other.
        profileStems[stem] = (profileStems[stem] || 0) + 1;
        if (profileStems[stem] > 1)
            stem += "-" + profileStems[stem];
        for (const size of profileSizes)
            captureAt(app, profilePrefix + stem + "-" + size.label + "-" + size.width + "x" + size.height,
                      size.width, size.height);
        resizeApp(app, w, h);
    }

    function captureAt(app, name, w, h) {
        resizeApp(app, w, h);
        tryVerify(() => app.pageStack.currentPage !== null && !app.pageStack.busy);
        tryCompare(app.pageStack.currentPage, "status", PageStatus.Active);
        tryVerify(() => app.visible && app.contentItem.visible && app.pageStack.currentPage.visible);
        const sheet = findChild(app, "sheet");
        if (sheet && sheet.moving !== undefined)
            tryVerify(() => !sheet.moving);
        // Native page/text transitions can still be drawing after the stack
        // reports idle. Let their short fades finish before recording pixels.
        wait(500);
        verify(waitForPolish(testCase.Window.window));
        // A settled static page need not schedule another frame on its own.
        // Request a real render without changing any UI property.
        testCase.Window.window.update();
        verify(waitForRendering(app));
        // ApplicationWindow's real background is a sibling of contentItem.
        // Grab the production root so the image includes both, without a mock
        // backdrop or a second rendering of its controls.
        const shot = grabImage(app);
        compare(shot.width, w);
        compare(shot.height, h);
        shot.save(@OUTPUT@ + "/" + name + ".png");
        console.info("NATIVE_CAPTURE " + JSON.stringify({
            name: name, width: w, height: h,
            fontFamily: Theme.fontFamily,
            resolvedFont: captureFontProbe.fontInfo,
            fontSizeMedium: Theme.fontSizeMedium,
            pixelRatio: Theme.pixelRatio
        }));
    }
"""


def git_output(*args):
    result = subprocess.run(["git", "-C", str(ROOT), *args], capture_output=True,
                            text=True, check=False)
    return result.stdout.strip() if result.returncode == 0 else None


def executable(value):
    resolved = shutil.which(value) if value else None
    if not resolved:
        raise ValueError("set --runner or QMLTESTRUNNER to an executable Qt 6 qmltestrunner")
    return str(Path(resolved).resolve())


def png_dimensions(path):
    with path.open("rb") as stream:
        header = stream.read(24)
    if len(header) != 24 or header[:8] != b"\x89PNG\r\n\x1a\n" or header[12:16] != b"IHDR":
        raise ValueError(f"not a PNG image: {path}")
    return struct.unpack(">II", header[16:24])


def production_font_environment(state, env):
    """Use the packaged fonts, without the host's fallback font collection."""
    font_directory = ROOT / "marathon-fonts/source-sans-3"
    alias_file = ROOT / "marathon-fonts/60-marathon-sail-sans.conf"
    expected = font_directory / "SourceSans3-Light.ttf"
    for path in (expected, alias_file):
        if not path.is_file():
            raise ValueError(f"required production font input is absent: {path}")
    matcher = shutil.which("fc-match")
    if matcher is None:
        raise ValueError("Fontconfig fc-match is required to verify the production capture font")
    config = ET.Element("fontconfig")
    ET.SubElement(config, "dir").text = str(font_directory)
    ET.SubElement(config, "cachedir").text = str(state / "font-cache")
    ET.SubElement(config, "include").text = str(alias_file)
    config_file = state / "fonts.conf"
    ET.ElementTree(config).write(config_file, encoding="utf-8", xml_declaration=True)
    env.update(FONTCONFIG_FILE=str(config_file), FONTCONFIG_PATH=str(state))
    # A caller's Qt font-directory override must not reintroduce host fonts.
    env.pop("QT_QPA_FONTDIR", None)
    query = "Sail Sans Pro Light"
    match = subprocess.run([matcher, "--format=%{file}\n%{family}\n%{style}\n", query],
                           env=env, capture_output=True, text=True, timeout=10, check=False)
    lines = match.stdout.splitlines()
    if match.returncode or len(lines) != 3:
        raise ValueError(f"fc-match could not resolve {query}: {match.stderr.strip()}")
    resolved = Path(lines[0]).resolve()
    if resolved != expected.resolve():
        raise ValueError(f"{query} resolved to {resolved}; expected {expected}")
    return {
        "isolation": "Only repository source-sans-3 fonts and the production Sail Sans alias configuration",
        "font_directory": str(font_directory),
        "fontconfig_alias_file": str(alias_file),
        "fontconfig_alias_sha256": hashlib.sha256(alias_file.read_bytes()).hexdigest(),
        "fc_match": str(Path(matcher).resolve()),
        "requested_family": query,
        "matched_file": str(resolved),
        "repository_file": resolved.relative_to(ROOT).as_posix(),
        "matched_file_sha256": hashlib.sha256(resolved.read_bytes()).hexdigest(),
        "matched_family": lines[1],
        "matched_style": lines[2],
        "match_scope": "Fontconfig alias preflight; each image also records a Qt text probe's resolved family and style",
    }


def source_inputs(apps):
    """Fingerprint the actual inputs, independently of a publication commit ID."""
    directories = [*(f"apps/{app}" for app in apps), "marathon-silica/Marathon/Silica",
                   "tools/native-ui-consistency/capture_templates", "marathon-fonts"]
    trees = []
    for directory in directories:
        files = sorted(p for p in (ROOT / directory).rglob("*") if p.is_file()
                       and (p.suffix in {".qml", ".js", ".json"} or p.name == "qmldir"
                            or p.name.endswith(".qml.in")
                            or (directory == "marathon-fonts" and p.suffix in {".ttf", ".conf"})))
        entries = [(p.relative_to(ROOT).as_posix(), hashlib.sha256(p.read_bytes()).hexdigest())
                   for p in files]
        content = "".join(f"{name}\0{digest}\n" for name, digest in entries).encode()
        trees.append({"path": directory, "file_count": len(entries),
                      "source_sha256": hashlib.sha256(content).hexdigest(),
                      "git_tree": git_output("rev-parse", f"HEAD:{directory}")})
    files = [Path(__file__), ROOT / "packaging/packages/keel-silica/APKBUILD"]
    selected = {
        "settings": ["SettingsApp.qml", "pages/DeveloperPage.qml", "pages/DeveloperInputPage.qml"],
        "email": ["EmailApp.qml", "pages/InboxPage.qml", "pages/MailMessagePage.qml"],
        "phone": ["PhoneApp.qml", "pages/IncomingCallPage.qml", "pages/PeopleTab.qml"],
        "notes": ["NotesApp.qml", "pages/NotesWorkspace.qml", "pages/TasksPage.qml", "pages/NoteEditorPage.qml"],
        "pilot": ["ui/pages/MainPage.qml", "ui/components/Conversation.qml", "ui/components/PromptField.qml"],
    }
    for app in apps:
        files.extend(ROOT / "apps" / app / name for name in selected[app])
    return {"tree_digest_format": "SHA-256 of sorted UTF-8 'repository-relative-path NUL file-sha256 LF' records; QML, JS, JSON, qmldir and .qml.in files, plus TTF and conf files in marathon-fonts",
            "trees": trees,
            "files": {p.relative_to(ROOT).as_posix(): hashlib.sha256(p.read_bytes()).hexdigest()
                      for p in files}}


def review_report(path):
    root = ET.parse(path).getroot()
    versions = sorted({p.get("value", "") for p in root.iter("property")
                       if p.get("name") == "QtVersion"})
    cases = [c for c in root.iter("testcase") if "::test_" in c.get("name", "")]
    failed = any(list(root.iter(tag)) for tag in ("failure", "error", "skipped"))
    if not cases or not versions or any(not v.startswith("6.") for v in versions) or failed:
        raise ValueError("the native capture harness did not complete on Qt 6 without failures or skips")
    return versions


def keel_version():
    """Pinned Keel version and commit from the package recipe."""
    values = {}
    for line in (ROOT / "packaging/packages/keel-silica/APKBUILD").read_text(encoding="utf-8").splitlines():
        key, sep, value = line.partition("=")
        if sep and key in {"pkgver", "_commit"}:
            values[key] = value.strip()
    return {"version": values.get("pkgver"), "commit": values.get("_commit")}


def host_qt_version():
    for tool, query in (("qtpaths6", ["--qt-query", "QT_VERSION"]), ("qtpaths", ["--qt-query", "QT_VERSION"]),
                        ("qmake6", ["-query", "QT_VERSION"]), ("qmake", ["-query", "QT_VERSION"])):
        found = shutil.which(tool)
        if found:
            result = subprocess.run([found, *query], capture_output=True, text=True, check=False)
            if result.returncode == 0 and result.stdout.strip().startswith("6."):
                return result.stdout.strip()
    return None


def profile_record(profile_id):
    profile = PROFILES[profile_id]
    return {
        "id": profile_id,
        "name": profile["name"],
        "runner": profile["runner"],
        "units": "scaled units = px / scale_factor, scale_factor = dpi / 160 (shell Constants.scaleFactor); "
                 "size_class uses the 600/840/1200-unit breakpoints",
        "sizes": [size_scale(profile_id, label, w, h, source) for label, w, h, source in profile["sizes"]],
        "not_captured": [{"cell": cell, "blocker": blocker} for cell, blocker in profile["not_captured"]],
    }


def capture_r1(screen, output, manifest):
    """F1: run the R1 shell self-test once per state with --capture."""
    _, width, height, _ = PROFILES["F1"]["sizes"][0]
    errors = []
    for state, extra in R1_STATES:
        prefix = f"F1-{state}-"
        for stale in output.glob(f"{prefix}*.png"):
            stale.unlink()
        log = output / f"F1-{state}.log"
        run = {"app": "r1-shell", "state": state, "status": "failed", "log": log.name,
               "environment": extra, "images": []}
        manifest["runs"].append(run)
        env = dict(os.environ, QT_QPA_PLATFORM="offscreen", QT_QUICK_BACKEND="software",
                   QT_SCALE_FACTOR="1", MARATHON_CAPTURE_DIR=str(output),
                   MARATHON_CAPTURE_PREFIX=prefix, LC_ALL="C.UTF-8", TZ="UTC",
                   # 2026-12-17 08:09:00 UTC: every state renders the same clock,
                   # so only a theme or text-size change can make frames differ.
                   MARATHON_CAPTURE_EPOCH_MS="1797494940000", **extra)
        try:
            with log.open("w", encoding="utf-8") as stream:
                result = subprocess.run([screen, "--self-test", "--capture"], cwd=output, env=env,
                                        stdout=stream, stderr=subprocess.STDOUT, timeout=60, check=False)
            if result.returncode:
                raise ValueError(f"marathon-screen exited {result.returncode}; see {log}")
            frames = [json.loads(line.split("NATIVE_CAPTURE ", 1)[1])
                      for line in log.read_text(encoding="utf-8").splitlines() if "NATIVE_CAPTURE " in line]
            if not frames:
                raise ValueError(f"marathon-screen wrote no NATIVE_CAPTURE frames; see {log}")
            for frame in frames:
                path = output / frame["file"]
                if png_dimensions(path) != (width, height):
                    raise ValueError(f"wrong capture dimensions: {path}")
                run["images"].append({**frame, "size_class": size_class(width, DEFAULT_DPI),
                                      "sha256": hashlib.sha256(path.read_bytes()).hexdigest()})
            run["status"] = "captured"
            print(f"[native-capture] F1 {state}: {len(frames)} PNGs")
        except (OSError, ValueError, subprocess.TimeoutExpired) as error:
            errors.append(f"F1 {state}: {error}")
            run["error"] = str(error)
            print(f"[native-capture] FAIL F1 {state}: {error}", file=sys.stderr)
    # A state whose every frame matches the dark run byte for byte did not
    # change the UI. Keep the record, drop the duplicate PNGs, and report the
    # state as not captured so identical frames never count as coverage.
    reference = {i["sequence"]: i["sha256"] for r in manifest["runs"]
                 if r["state"] == "dark" and r["status"] == "captured" for i in r["images"]}
    for run in manifest["runs"]:
        if run["state"] == "dark" or run["status"] != "captured" or not reference:
            continue
        if all(reference.get(i["sequence"]) == i["sha256"] for i in run["images"]):
            for image in run["images"]:
                (output / image["file"]).unlink(missing_ok=True)
            run["status"] = "identical to dark"
            manifest["profile"]["not_captured"].append({
                "cell": run["state"],
                "blocker": f"every frame with {run['environment']} matches the dark run byte for byte; "
                           "the R1 shell has no theme or text-size path for it to change"})
    return errors


def expected_images(app, batch, prefix):
    """(file stem, width, height, description) the template writes for a batch."""
    if not batch["sizes"]:
        return list(SCENES[app])
    expected = []
    seen = {}
    for name, _, _, description in SCENES[app]:
        stem = scene_stem(name)
        seen[stem] = seen.get(stem, 0) + 1
        if seen[stem] > 1:
            stem = f"{stem}-{seen[stem]}"
        expected += [(f"{prefix}{stem}-{size['label']}-{size['width']}x{size['height']}",
                      size["width"], size["height"], description) for size in batch["sizes"]]
    return expected


def capture_app(app, batch, prefix, output, runner, keel, icons, manifest):
    """Run one app's capture template at one pixel ratio; return its errors."""
    suffix = f"-{batch['label']}" if batch["label"] else ""
    report = output / f"{app}{suffix}.xml"
    log = output / f"{app}{suffix}.log"
    ratio = keel_pixel_ratio(batch["dpi"])
    expected = expected_images(app, batch, prefix)
    for name, _, _, _ in expected:
        (output / f"{name}.png").unlink(missing_ok=True)
    report.unlink(missing_ok=True)
    run = {"app": app, "size": batch["label"], "status": "failed", "report": report.name,
           "log": log.name, "fixtures": f"apps/{app}/tests/stubs",
           "dpi": batch["dpi"], "dpi_source": batch["dpi_source"], "keel_pixel_ratio": ratio,
           "images": []}
    manifest["runs"].append(run)
    name = f"{app}{suffix}"
    try:
        with tempfile.TemporaryDirectory(prefix=f"marathon-capture-{app}-") as temporary:
            state = Path(temporary)
            harness = state / "tst_capture.qml"
            text = (TEMPLATES / f"{app}.qml.in").read_text(encoding="utf-8")
            text = text.replace("@HELPERS@", HELPERS)
            text = text.replace("@REPO@", ROOT.as_uri())
            text = text.replace("@OUTPUT@", json.dumps(str(output)))
            text = text.replace("@PROFILE_SIZES@", json.dumps(batch["sizes"]))
            text = text.replace("@PROFILE_PREFIX@", json.dumps(prefix))
            harness.write_text(text, encoding="utf-8")
            command = [runner, "-import", str(keel), "-import", str(ROOT / "marathon-silica"),
                       "-import", str(ROOT / f"apps/{app}/tests/stubs"),
                       "-input", str(harness), "-o", "-,txt", "-o", f"{report},junitxml"]
            env = dict(os.environ, KEEL_DCONF_FILE=str(state / "configuration.json"),
                       QT_QPA_PLATFORM="offscreen", QT_QUICK_BACKEND="software",
                       QT_FORCE_STDERR_LOGGING="1", QT_SCALE_FACTOR="1",
                       KEEL_THEME_PIXEL_RATIO=repr(ratio),
                       QML_XHR_ALLOW_FILE_READ="1", KEEL_THEME_ICON_DIRS=icons,
                       LC_ALL="C.UTF-8", TZ="UTC")
            run["fonts"] = production_font_environment(state, env)
            with log.open("w", encoding="utf-8") as stream:
                result = subprocess.run(command, cwd=ROOT, env=env, stdout=stream,
                                        stderr=subprocess.STDOUT, timeout=240, check=False)
            if result.returncode:
                raise ValueError(f"qmltestrunner exited {result.returncode}; see {log}")
            run["qt_versions"] = review_report(report)
        run["theme_evidence"] = [line.split("NATIVE_CAPTURE ", 1)[1]
                                 for line in log.read_text(encoding="utf-8").splitlines()
                                 if "NATIVE_CAPTURE " in line]
        # Keel must have taken the ratio: a frame at any other ratio is not
        # evidence for this size.
        for record in run["theme_evidence"]:
            shown = json.loads(record)["pixelRatio"]
            if abs(shown - ratio) > 1e-6:
                raise ValueError(f"Keel rendered at pixelRatio {shown}, expected {ratio}; see {log}")
        for file, width, height, description in expected:
            path = output / f"{file}.png"
            if png_dimensions(path) != (width, height):
                raise ValueError(f"wrong capture dimensions: {path}")
            run["images"].append({"file": path.name, "width_px": width, "height_px": height,
                                  "width_units": round(units(width, batch["dpi"]), 1),
                                  "height_units": round(units(height, batch["dpi"]), 1),
                                  "size_class": size_class(width, batch["dpi"]),
                                  "keel_pixel_ratio": ratio, "state": "fixture default",
                                  "description": description,
                                  "sha256": hashlib.sha256(path.read_bytes()).hexdigest()})
        run["status"] = "captured"
        print(f"[native-capture] {name}: {len(run['images'])} PNGs at pixelRatio {ratio:g}, "
              f"Qt {', '.join(run['qt_versions'])}")
        return []
    except (OSError, ValueError, ET.ParseError, subprocess.TimeoutExpired) as error:
        run["error"] = str(error)
        print(f"[native-capture] FAIL {name}: {error}", file=sys.stderr)
        if log.exists():
            print("\n".join(log.read_text(encoding="utf-8").splitlines()[-35:]), file=sys.stderr)
        return [f"{name}: {error}"]


def manifest_path(output, profile):
    return output / (f"manifest-{profile}.json" if profile else "manifest.json")


def main_r1(args):
    if args.r1_screen is None or not args.r1_screen.is_file():
        raise ValueError("set --r1-screen or R1_SCREEN to the host-built marathon-screen")
    output = args.output.resolve()
    output.mkdir(parents=True, exist_ok=True)
    manifest = {
        "kind": "native-design-review",
        "source_commit": git_output("rev-parse", "HEAD"),
        "source_parents": (git_output("rev-parse", "HEAD^@") or "").split(),
        "source_tree": git_output("rev-parse", "HEAD^{tree}"),
        "source_dirty": bool(git_output("status", "--porcelain", "--untracked-files=no")),
        "repository": str(ROOT),
        "screen": str(args.r1_screen.resolve()),
        "qt_version": host_qt_version(),
        "keel": "not used: the R1 shell does not load Keel",
        "renderer": "Qt Quick offscreen software, Qt device scale 1",
        "profile": profile_record("F1"),
        "data": "Self-test fixtures in an isolated temporary storage directory",
        "limits": [
            "Frames are taken where the self-test calls board.checkFrame, so screens it does not visit are absent",
            "Host renders do not prove touch, wheel, frame pacing or legibility on the 2.88-inch panel",
            "Fonts come from the host font configuration, not the QNX image's DejaVu Sans",
        ],
        "runs": [],
    }
    errors = capture_r1(str(args.r1_screen.resolve()), output, manifest)
    manifest_path(output, "F1").write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")
    print(f"[native-capture] evidence: {manifest_path(output, 'F1')}")
    return 1 if errors else 0


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--output", required=True, type=Path,
                        help="directory for PNGs plus provenance and native runtime evidence")
    parser.add_argument("--runner", default=os.environ.get("QMLTESTRUNNER", "qmltestrunner"))
    parser.add_argument("--keel-qml", default=os.environ.get("KEEL_QML"), type=Path)
    parser.add_argument("--icons", default=os.environ.get("KEEL_THEME_ICON_DIRS"),
                        help="real theme icon directories, separated by the platform path separator")
    parser.add_argument("--app", action="append", choices=SCENES,
                        help="capture only this app; repeat to select several")
    parser.add_argument("--profile", choices=PROFILES,
                        help="capture one form-factor profile (F1 is the R1 shell; F2-F6 render app scenes at the profile sizes)")
    parser.add_argument("--r1-screen", default=os.environ.get("R1_SCREEN"), type=Path,
                        help="host-built platforms/rabbit-r1/qnx marathon-screen, required for --profile F1")
    args = parser.parse_args()
    try:
        if args.profile == "F1":
            return main_r1(args)
        runner = executable(args.runner)
        if args.keel_qml is None:
            raise ValueError("set --keel-qml or KEEL_QML to the real Keel build's qml directory")
        keel = args.keel_qml.resolve()
        if not (keel / "Sailfish/Silica/qmldir").is_file():
            raise ValueError(f"Sailfish.Silica is absent from {keel}")
        if not args.icons or any(not Path(p).is_dir() for p in args.icons.split(os.pathsep)):
            raise ValueError("set --icons or KEEL_THEME_ICON_DIRS to the built native theme icon directories")
        output = args.output.resolve()
        output.mkdir(parents=True, exist_ok=True)
        apps = list(dict.fromkeys(args.app or SCENES))
        manifest = {
            "kind": "native-design-review",
            "source_commit": git_output("rev-parse", "HEAD"),
            "source_parents": (git_output("rev-parse", "HEAD^@") or "").split(),
            "source_tree": git_output("rev-parse", "HEAD^{tree}"),
            "source_dirty": bool(git_output("status", "--porcelain", "--untracked-files=no")),
            "source_inputs": source_inputs(apps),
            "repository": str(ROOT),
            "runner": runner,
            "keel_qml": str(keel),
            "icon_dirs": args.icons.split(os.pathsep),
            "renderer": "Qt Quick offscreen software, Qt device scale 1, Keel theme pixel ratio dpi / 320 per run",
            "data": "Synthetic fixture data only; no real account, message, contact or provider is read",
            "limits": [
                "Visual review captures, not pixel comparison tests or proof of all app states",
                "Native controls and production QML; app services use the existing test fixtures",
                "Pilot uses the production MainPage in a shared native ApplicationWindow, as its native tests do",
                "No shell decorations, system keyboard, modem/provider integration or device GPU evidence",
                "Repository fonts are isolated and checked; Qt/Keel versions and graphics backends can still change rasterization",
            ],
            "keel": keel_version(),
            "runs": [],
        }
        prefix = ""
        # One qmltestrunner process per profile size: Keel reads its pixel
        # ratio when the app starts, as on a device, so each size gets the
        # ratio its dpi gives. Without a profile the scenes keep pixelRatio 1.
        batches = [{"label": None, "sizes": [], "dpi": NATIVE_DPI, "dpi_source": NATIVE_DPI_SOURCE}]
        if args.profile:
            manifest["profile"] = profile_record(args.profile)
            prefix = f"{args.profile}-"
            batches = [{"label": size["label"], "dpi": size["dpi"], "dpi_source": size["dpi_source"],
                        "sizes": [{"label": size["label"], "width": size["width_px"], "height": size["height_px"]}]}
                       for size in manifest["profile"]["sizes"]]
        errors = []
        for app in apps:
            for batch in batches:
                errors += capture_app(app, batch, prefix, output, runner, keel, args.icons, manifest)
                manifest_path(output, args.profile).write_text(json.dumps(manifest, indent=2) + "\n",
                                                               encoding="utf-8")
        print(f"[native-capture] evidence: {manifest_path(output, args.profile)}")
        return 1 if errors else 0
    except (OSError, ValueError) as error:
        print(f"[native-capture] FAIL: {error}", file=sys.stderr)
        return 2


if __name__ == "__main__":
    sys.exit(main())
