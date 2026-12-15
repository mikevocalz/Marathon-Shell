# Dual-screen Marathon

Marathon supports one Qt window spanning two regions. The existing shell, lock
screen, keyboard and foreground task stay in the first region. A scrollable
launcher on the right or bottom opens apps in the first region. It uses the
same filtered app model as Home and unloads while locked, during setup, when
the screen turns off and during permission prompts. This mode does not drive
two independent DRM outputs or run two foreground tasks.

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
when the process exits. These tools run inside the shell. The launcher still
targets the primary task. Independent Wayland foreground tasks are outside
this simulator's scope.
