# Form-factor captures, 19 December 2026

These are the §5 form-factor captures for the Marathon 2 visual audit, one folder per
form factor. Each folder holds the PNGs, `manifest-<profile>.json` and a
`contact-sheet.png`. The images are not new renders. They are the CI artifacts of
run [50550802839](https://github.com/mikevocalz/Marathon-Shell/actions/runs/50550802839),
copied byte for byte, so each PNG still matches the SHA-256 in its manifest.

- **Source.** The manifests record `0dc7cb25`, the pull-request merge commit CI
  checks out. Its parents are base `c837ea5a` (`local/marathon-qnx`) and PR #34
  head `f8371ee1`.
- **Qt.** 6.12.1 on alpine:edge, arm64, with the offscreen software renderer
  and Qt device scale 1.
- **Keel.** F2–F6 use `keel-silica` 0.1.0 at `0df499bf`. F1 does not load Keel.
- **Scale.** Each F2–F6 size renders in its own run at the Keel `pixelRatio` the
  shell would publish on that panel, dpi / 320 (`ambience.rs` `set_scale`), and
  the run fails if Keel reports any other ratio. The dpi is `display.scale_dpi`
  from the size's `device.toml`. The OnePlus 6 has none, so it uses the panel's
  ppi from its size and diagonal, which is what the shell reads from Qt on that
  phone. Sizes without a device run at 160 dpi, the 1× scale
  [ADAPTIVE_SHELL.md](../../ADAPTIVE_SHELL.md) tries its previews at. Each
  manifest records the dpi and where it came from.
- **Size class.** Computed from scaled units, px / (dpi / 160), against the
  600/840/1200-unit breakpoints. The manifests record both px and units.
- **Data.** Synthetic fixtures only: the app test stubs for F2–F6, and the
  self-test's isolated storage for F1.

| Form factor | Folder | Size: px, dpi (source), Keel `pixelRatio`, units, class | Captured | Not captured |
|---|---|---|---|---|
| F1 Rabbit R1 | `F1-rabbit-r1/` | 480×640, raw px, no Keel, compact. These before frames predate the R1 unit: the QNX shell now scales by 180 / 160 = 1.125 px per unit, 427×569 u (see "F1 after the R1 theme and scale fix") | 9 | 4 |
| F2 Square keyboard phone | `F2-square-phone/` | Q25 720×720, 240 (`scale_dpi`), 0.75, 480 u, compact; CM5 720×720, 254 (`scale_dpi`), 0.794, 454 u, compact | 24 | 1 |
| F3 Tall phone | `F3-tall-phone/` | Librem 5 720×1440, 287 (`scale_dpi`), 0.897, 401 u, compact; OnePlus 6 1080×2280, 401.7 (panel ppi), 1.255, 430 u, compact | 24 | 1 |
| F4 Tablet | `F4-tablet/` | 1280×800 large, 800×1280 medium, split 640×800 medium; all 160 (default), 0.5 | 36 | 1 |
| F5 Foldable | `F5-foldable/` | 884×844 expanded, split keyboard 634×784 medium, clamshell 412×920 compact; all 160 (default), 0.5 | 36 | 2 |
| F6 Desktop window | `F6-desktop/` | 1024×768 expanded, resized 1366×700 large; both 160 (default), 0.5 | 24 | 1 |

F1 frames come from `marathon-screen --self-test --capture`, one at each point
where the self-test calls `board.checkFrame`: lock, Home, Quick Settings and
task tiles. F2–F6 render each app scene of `capture_native.py` (Settings
developer tools, Mail, Phone, Notes, Pilot) at every profile size. The Q25
and CM5 share a 720×720 panel but not a scale: all 12 CM5 frames differ from
their Q25 counterparts, rendered at 0.794 against 0.75.

The three Settings scenes (`developer-r1`, `developer-phone`,
`developer-tablet`) resize one page, so within a size they show the same
layout. Each run's log is `<app>-<size>.log` next to its JUnit report; the
logs are not committed (`*.log` is ignored) and stay in the CI artifact.

## F1 after the R1 theme and scale fix

`F1-rabbit-r1/after/` holds the same nine F1 frames after the R1 QNX shell
moved to the `R1Theme` token singleton and a 1.125 device scale (slices 2
and 4 of the fix phase, [PR #37](https://github.com/mikevocalz/Marathon-Shell/pull/37)).
They are the `r1-native-review` artifact of run [50552972390](https://github.com/mikevocalz/Marathon-Shell/actions/runs/50552972390), copied byte for
byte; the manifest records the pull-request merge commit CI checked out.
The frames one level up are the before set. Light and large text are still
byte-identical to dark: the theme has one dark ambience and no text-size
path yet.

### What an R1 unit measures

The QNX shell has a scale. `platforms/rabbit-r1/qnx/src/devices/qnx/R1Theme.qml:20-27`
sets `dpi` 180 over `baseDPI` 160, so `scaleFactor` is 1.125 px per unit, the
same unit the R1 Linux session gets from `MARATHON_FORCE_DPI=180`
(`platforms/rabbit-r1/config/marathon-shell-session:20`). The same comment
gives the panel as 277.8 ppi, which matches 480 × 640 px over a 2.88 in
diagonal (800 px ÷ 2.88 in).

| Quantity | Value | Source |
|---|---|---|
| 1 px | 0.0914 mm | 25.4 ÷ 277.8 |
| 1 unit | 1.125 px, 0.103 mm | `R1Theme.qml:25-27` |
| 44 units | 49.5 px, about 4.5 mm | `R1Theme.qml:23` |
| `touchTargetMinimum` | 51 px, 4.7 mm | `R1Theme.qml:29`, `max(44, round(45 × 1.125))` |
| 7 mm touch floor | 76.6 px, 68 units; about 80 px rounded up | 7 ÷ 0.0914 |

A 44-unit target is about 4.5 mm on the R1, short of a 7 mm floor. Size R1
touch targets from the 7 mm figure, about 80 px, not from 44 units.

These figures are provisional. `devices/rabbit/r1/BRINGUP.md:105-107` lists
the 480 × 640 portrait canvas and 180 dpi as preview choices that still need
device evidence, including the physical dimensions.

## Not captured, with the blocker

- **F1 light and large text.** Every frame with `SHURI_APPEARANCE=day`, or with
  `SHURI_LARGE=1`, is byte-identical to the dark run. The R1 shell has no theme
  or text-size path, so the duplicates were dropped.
- **F1 reduced motion and ambiences.** The R1 shell has no setting for either.
- **F2, F3 and F6 shell surfaces and desktop chrome.** Full-shell capture needs
  the compositor. Only app pages run in qmltestrunner.
- **F4 `--tablet-preview` shell.** Same blocker. The app pages are rendered at
  tablet sizes instead.
- **F5 posture keys F4–F8.** The keys drive the `--fold-preview` shell, which
  needs the compositor.
- **F5 dual screen.** `feature/duo-simulator` and `feature/hinge-layout` are not
  merged into the base.

These are host renders. They don't show touch, wheel input, frame pacing or
legibility on a physical panel.

## Reproduce

```sh
python3 tools/native-ui-consistency/capture_native.py --profile F1 \
    --r1-screen <build>/src/devices/qnx/marathon-screen --output <dir>
python3 tools/native-ui-consistency/capture_native.py --profile F4 --output <dir>   # needs KEEL_QML, icons, qmltestrunner
python3 tools/native-ui-consistency/contact_sheet.py <dir>
```

In CI, the `r1-host` job runs F1 and the `native-ui` job runs F2–F6.
