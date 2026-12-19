# Form-factor captures, 19 December 2026

These are the §5 form-factor captures for the Marathon 2 visual audit, one folder per
form factor. Each folder holds the PNGs, `manifest-<profile>.json` and a
`contact-sheet.png`. The images are not new renders. They are the CI artifacts of
run [50501557136](https://github.com/mikevocalz/Marathon-Shell/actions/runs/50501557136),
copied byte for byte, so each PNG still matches the SHA-256 in its manifest.

- **Source.** The manifests record `cf20ab9f`, the pull-request merge commit CI
  checks out. Its parents are base `c837ea5a` (`local/marathon-qnx`) and PR #34
  head `7b52e0bf`.
- **Qt.** 6.12.1 on alpine:edge, arm64, with the offscreen software renderer
  and Qt device scale 1.
- **Keel.** F2–F6 use `keel-silica` 0.1.0 at `0df499bf`. F1 does not load Keel.
- **Data.** Synthetic fixtures only: the app test stubs for F2–F6, and the
  self-test's isolated storage for F1.

| Form factor | Folder | Sizes (size class) | Captured | Not captured |
|---|---|---|---|---|
| F1 Rabbit R1 | `F1-rabbit-r1/` | 480×640 (compact) | 9 | 4 |
| F2 Square keyboard phone | `F2-square-phone/` | Q25 720×720, CM5 720×720 (medium) | 24 | 1 |
| F3 Tall phone | `F3-tall-phone/` | Librem 5 720×1440 (medium), OnePlus 6 1080×2280 (expanded) | 24 | 1 |
| F4 Tablet | `F4-tablet/` | 1280×800 (large), 800×1280 (medium), split 640×800 (medium) | 36 | 1 |
| F5 Foldable | `F5-foldable/` | 884×844 (expanded), split keyboard 634×784 (medium), clamshell 412×920 (compact) | 36 | 2 |
| F6 Desktop window | `F6-desktop/` | 1024×768 (expanded), resized 1366×700 (large) | 24 | 1 |

F1 frames come from `marathon-screen --self-test --capture`, one at each point
where the self-test calls `board.checkFrame`: lock, Home, Quick Settings and
task tiles. F2–F6 render each app scene of `capture_native.py` (Settings
developer tools, Mail, Phone, Notes, Pilot) at every profile size. The CM5
size is the same as the Q25's, so its frames only add the `scale_dpi` record
(254 instead of 240).

## F1 after the R1 theme and scale fix

`F1-rabbit-r1/after/` holds the same nine F1 frames after the R1 QNX shell
moved to the `R1Theme` token singleton and a 1.125 device scale (slices 2
and 4 of the fix phase, [PR #37](https://github.com/mikevocalz/Marathon-Shell/pull/37)).
They are the `r1-native-review` artifact of run [50552972390](https://github.com/mikevocalz/Marathon-Shell/actions/runs/50552972390), copied byte for
byte; the manifest records the pull-request merge commit CI checked out.
The frames one level up are the before set. Light and large text are still
byte-identical to dark: the theme has one dark ambience and no text-size
path yet.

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
