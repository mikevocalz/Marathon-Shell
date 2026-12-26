# Dual-screen Marathon

Marathon supports two shapes of folding device. On one display with a hinge or
crease across it, one Qt window spans two regions. On a phone with two panels,
[each panel has a window](#two-screens). The rest of this page applies to both.

The existing shell, lock screen, keyboard and foreground task stay in the first
region, or on the primary screen. A scrollable launcher in the second opens
apps in the first. It uses the same filtered app model as Home and unloads
while locked, during setup, when the screen turns off and during permission
prompts.

## Two screens

The device's session script names the second panel, by Qt's name for its DRM
connector (`DSI1` for `DSI-1`), and says which touchscreen belongs to which
output. The Surface Duo's
[`duo-shell-session`](../packaging/packages/device-microsoft-epsilon-marathon/duo-shell-session)
writes Qt's eglfs configuration and sets

```sh
export MARATHON_COMPANION_SCREEN=DSI1
```

The posture sample is the same one, in the coordinates of both panels and the
gap between them. For the Duo that is 2784 × 1800 with the hinge from 1350 to 1434. It
must match the two panels' real sizes, or the shell stays on one screen.

The second panel is on only while both screens are in use. Locking, folding back,
a permission prompt, Quick Settings and a missing hinge sensor hide what is on it
and leave it black. After five seconds the compositor stops its CRTC, and at once
when the phone's display goes off. A phone with a backlight per panel names
the primary one in its profile (`BACKLIGHT`), and the other follows it.

Apps still see one `wl_output`, the primary screen's. An app moved to the second
screen keeps its surface and gets its frame callbacks from that screen's own
frames. A hardware keyboard types into the screen whose app was touched last.

## Run two apps

Open a native Wayland app, then select **Move [app] here** above the companion
launcher. Choose another app on the primary screen. Marathon reparents the
existing surface and keeps its process running while it is visible. The primary
task still owns system navigation and the on-screen keyboard. Use a hardware
keyboard for companion text input. Use **Return to launcher** to minimize the
companion or reopen it on the primary side through the task switcher.

The companion returns to the switcher when you lock, fold to a single pane,
open a permission prompt, change companion tabs or open search or quick
settings. Secure windows, unmapped windows and Deckard Android apps cannot
move to the companion. Test with a non-sensitive app pair first on a new port.

## Try it

On a device with mlite and the dconf CLI, run these in the shell user's session.
Use the actual window dimensions in **Qt logical pixels**. For a window of
800 × 600 with a 40-unit gap, run

```sh
scripts/device/fold-layout.sh VERTICAL 800 600 380 420 FLAT
```

After rotating to 600 × 800, try tabletop mode, then return to one pane.

```sh
scripts/device/fold-layout.sh HORIZONTAL 600 800 380 420 HALF_OPENED
scripts/device/fold-layout.sh reset
```

One-shot settings persist until reset. A device service can instead pipe
newline-delimited argument lists to `scripts/device/fold-layout.sh stream`.
Send `reset` when the window no longer spans the fold. The stream clears its
setting on normal exit. Publish an initial sample at session start, and a new
one after rotation, resizing, posture or display changes. The adapter takes
classified events. No specific sensor driver is assumed or installed.

## Linux hinge input

On a device with a Linux IIO hinge driver, Python 3.9+, mlite and the dconf
CLI, start the reader as the logged-in shell user. The reader looks for
one channel whose label is `hinge`. Use `--channel /path/to/raw` when the board
exposes a different name. Pass the opening, flat and folded-back thresholds
in increasing order in the sensor’s **raw units**, plus a noise margin in
the same units. Calibrate them for the board. These values only illustrate
a hypothetical channel that reports whole degrees.

```sh
scripts/device/hinge.py VERTICAL 1500 1440 720 780 --limits 20 170 340 --margin 3
```

Change the orientation and geometry when the display rotates. Below the
opening threshold, beyond the folded-back threshold and on sensor loss the
helper requests one pane. The board display driver owns panel power and
actual scanout dimensions. With a zero-width crease the flat state also uses
one pane. The helper retries discovery after disconnect, only publishes
changes and resets on normal exit. Do not run it alongside another posture
publisher. Run `python3 scripts/device/test_hinge.py` to exercise the reader
without a device.

## Native input contract

The Nemo.Configuration key `/marathon/display/foldingFeature` holds one JSON
string, replacing geometry and posture together. An example value is

```json
{"windowWidth":800,"windowHeight":600,"orientation":"VERTICAL","state":"FLAT","isSeparating":true,"occlusionType":"FULL","bounds":{"left":380,"top":0,"right":420,"bottom":600}}
```

An Android host can observe [WindowInfoTracker.windowLayoutInfo](https://developer.android.com/reference/kotlin/androidx/window/layout/WindowInfoTracker)
and forward a [FoldingFeature](https://developer.android.com/reference/kotlin/androidx/window/layout/FoldingFeature)
after transforming its window coordinates to Marathon's logical units. Do not
infer a hinge from aspect ratio or apply a universal sensor angle threshold.
A flat dual-panel hinge still occludes content. A separating crease with no
gap uses equal start and end coordinates. A flat continuous display uses
one pane. Missing, malformed, partial-span and stale samples revert to the
whole window. For a Linux port the board service supplies equivalent events.
The Deckard guest does not automatically provide host geometry.

The layout follows the supporting-pane pattern from
[Google's adaptive samples](https://github.com/android/adaptive-apps-samples)
and [Microsoft's Surface Duo samples](https://github.com/microsoft/surface-duo-window-manager-samples).
No Android runtime is required by the shell.

## Verification

Run `QT_QPA_PLATFORM=offscreen qmltestrunner -input tests/ui/tst_foldlayout.qml`.
On hardware check the gap with touch, rotate with an app open, launch from
the companion, lock and unlock, then reset. Check that Home pagination,
Wayland resizing and keyboard placement stay within the first pane.

## Duo simulator

On a Linux development desktop with the [host dependencies](../README.md#developing-on-a-host)
installed, run the current shell with a two-panel canvas.

```sh
MARATHON_DUO_SIMULATOR=1 MARATHON_FORCE_DPI=160 ./run.sh
```

For the full guest use an ARM64 Linux KVM host with virgl, the image toolchain
and a single-root image. Run `./scripts/qemu/duo.sh` to rebuild and boot, then
`./scripts/qemu/duo.sh --boot-only` to reuse the image. With a desktop the
wrapper selects GTK. Without one, connect to VNC on 127.0.0.1 port 5905.
The guest gets two 720 × 1440 panels separated by 60 pixels on one virtual GPU.
The direct kernel argument opts into the simulator. A/B boot is unsupported.

| Key | Action |
| --- | --- |
| F5 | Book |
| F6 | Tabletop |
| F7 | Separating crease with no gap |
| F8 | Single screen |
| F9 / F10 | Narrow or widen the gap by four logical pixels |

The simulator ignores persistent fold settings. Its second pane has Apps,
Scratchpad and Stopwatch tabs. Launch a primary app, type a note with the
host keyboard, start a stopwatch and change posture. Only the note and
stopwatch state are kept in memory across folds and locks. They disappear
when the process exits. These tools run inside the shell. The Apps tab also provides the native window move control.
