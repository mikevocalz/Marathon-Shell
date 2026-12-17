# Rabbit R1 shell preview

This is a Qt host fixture and an opt-in Marathon Linux QEMU profile.
There is no R1 boot image, Android APK or QNX BSP here. Keep the factory
bootloader locked. The emulator disk belongs to QEMU only.

## Compact profile in Marathon 2.0

The shell reads DEVICE_ID from the installed device profile or
MARATHON_DEVICE_ID from the environment. Use rabbit-r1 for the wheel or
compact for a touch-only handheld. The latter leaves arrow keys with apps.
The launcher, page indicators, lock clock, PIN keypad, quick settings
and active frames use the compact profile. Phone and large-screen profiles
retain their existing sizing. The R1 host window starts at 480 × 640 with the wheel on the right.
On a panel use its real mode and verify scale and input independently.

## Qt host and QNX input probe

Build the standalone probe from the repository root with a Qt 6.4+ kit.

```sh
cmake -S devices/rabbit/r1 -B build/compact
cmake --build build/compact
ctest --test-dir build/compact --output-on-failure
```

For an existing Qt for QNX kit, configure the same source directory using
that kit's qt-cmake in a separate build directory. Source the SDP environment
and set QNX_QT to the target kit prefix. The guard rejects host builds.

```sh
"$QNX_QT/bin/qt-cmake" -S devices/rabbit/r1 -B build/compact-qnx -DMARATHON_REQUIRE_QNX=ON -DBUILD_TESTING=OFF
cmake --build build/compact-qnx --target marathon-compact-probe
```

Deploy the executable with Qt Quick, the QNX platform plugin and the SVG image
plugin to a board that already runs Qt. Run marathon-compact-probe --self-test
for a bounded input check, then run it interactively for real input.
The automated check drives logical grids of 480 × 640, 640 × 480 and
480 × 640, even when a desktop compositor constrains the window. Expect
capacities of 12, 10 and 12 followed by “Compact navigation passed” and exit
status zero. Interactive mode uses the actual window bounds. Verify physical
rotation and wheel events separately.
The probe embeds the production grid calculations and shortcut component.
It exercises sample app selection only. It does not manage QNX windows,
start Linux services or launch installed apps. No R1 board support is assumed.

## Try it without a phone

From the repository root with Qt 6 Quick and SVG support installed, run
`qml devices/rabbit/r1/Preview.qml` (or `pyside6-qml devices/rabbit/r1/Preview.qml`).
Up and Down simulate wheel detents. Return selects an app. Press R to rotate and retain selection. Tap an icon
to select it directly. Esc or a tap returns from the sample screen.
The fixture uses Marathon icons and the same wheel logic as the shell.
It shows names instead of executing apps.

For the real shell on a configured [Linux builder](../../../docs/BUILDING.md),
run `scripts/qemu/rabbit-r1.sh --boot` with a single-root QEMU build.
Portrait is the default. Pass `--landscape` before `--boot` to test an already rotated 640 × 480 compositor.
Use `--boot-only` only after rebuilding with these changes. This shares
the normal QEMU disk. With a locally built shell, use
`MARATHON_DEVICE_ID=rabbit-r1 MARATHON_FORCE_DPI=180 ./run.sh`.
Complete setup and unlock. On an app page turn through the filtered apps,
including the last partial page. Return activates the highlighted tile.
Use normal touch navigation for Back, Hub, Frames and system prompts.
Check that locking, editing and opening search disable wheel shortcuts.
Confirm that the normal QEMU launcher still uses its phone layout.

## Typing

Rabbit’s original Terminal Mode used a clockwise quarter turn to summon
the keyboard with the wheel at the bottom. Marathon uses the input panel
request as the trigger. Focus a text field, physically turn clockwise and
check the 640 × 480 scene. The shell rotates the Qt scene counterclockwise
on a fixed portrait surface. Dismiss the keyboard and turn upright again.
An already-landscape surface needs no second transform. With the keyboard
open, check that the wheel moves the cursor left and right. Confirm this
on both a Qt field and a Wayland client. Verify the four corner touches,
focus, cursor position, lock and return to the same draft.

This is a software policy. There is no IMU listener or firmware change.
The standalone grid probe only exercises the launcher. Use the full
shell for text entry.

## Existing Linux session

[UBports](https://devices.ubuntu-touch.io/device/r1/) lists an R1 Halium 12 port.
For a lab system **already running Linux with Wayland**, install a compatible
Marathon build with its services and the Qt 6 Wayland plugin. From the
graphical user session run
`platforms/rabbit-r1/config/marathon-shell-session`. This starts the actual
shell as a full-screen client and uses a separate socket for its apps.
The host compositor retains hardware control. The wrapper checks socket
paths only. It does not establish that the HAL, graphics, D-Bus services
or input routing work. Do not run concurrent Marathon sessions on one user bus.

[Rabbit's Linux panel driver](https://github.com/rabbit-hmi-oss/android_kernel_rabbit_mt6765/blob/8167c8c1087f057d2ef302fc93b47554291687ec/drivers/misc/mediatek/lcm/ili9883_boe_mipi_hd/ili9883_boe_mipi_hd.c)
sets FRAME_WIDTH to 480 and FRAME_HEIGHT to 640. The
[r1metal kernel work](https://github.com/nesdeq/r1metal-rabbit-r1/tree/main/kernel)
is another Linux reference. Its single-process userspace cannot host the
Marathon service stack as shipped.

## What needs device evidence

The 480 × 640 portrait canvas and 180 UI DPI are preview choices.
Confirm natural panel orientation, touch transform, physical dimensions
and usable app area before setting a device profile. The
[R1 Android key layout](https://github.com/techyminati/android_device_rabbit_r1/blob/a012580bc5fe1781d7718d0567ce8fea753d9595/configs/keylayout/och1970_holl_key.kl)
maps 103 and 108 to Up and Down. Check actual event delivery and repeat
on the target. Power remains a system key.

Only on an already ADB-authorized Android R1, optionally run
`python3 devices/rabbit/r1/probe.py`. It reads a few properties, display
metrics and presence of the named input device. Stock units may have no
ADB access. Skip this step in that case. No unlock or root is needed
for the desktop fixture.

The [MP01](../../minimal/mp01/READY.md) and [Jolla](../../jolla/jp2601/BRINGUP.md)
ports need board-specific memory reservations, display handoff and storage
support. Their boot binaries and offsets do not carry over to MT6765.
Establish recovery and a verified board description first. Validate early
console, timers, interrupts, RAM and framebuffer before storage writes.
Then check touch, wheel, suspend, charging, thermals, audio, radio and camera.
Add a build manifest only with a real kernel and boot target. For QNX,
startup and drivers plus a shell platform adaptation are separate work.
Marathon currently depends on Linux services and its Wayland compositor.

## QtQuick.Window on a minimal Qt 6 QNX kit

Qt 6 exposes Window through QtQuick. The compact preview can use that
directly, while shell files that import QtQuick.Window require its compatibility
module. Check the target with `marathon-compact-probe --check-window`. It
creates a hidden Window through the explicit import. If the module is missing,
build it with the same target kit used for the probe. This follows the Qt 6
qtdeclarative/src/quick/window module definition.

```sh
stage="$PWD/build/marathon-runtime"
"$QNX_QT/bin/qt-cmake" -S devices/rabbit/r1/quickwindow -B build/window-qnx -DCMAKE_BUILD_TYPE=Release
cmake --build build/window-qnx
cmake --install build/window-qnx --prefix "$stage"
cmake --install build/compact-qnx --prefix "$stage"
cp devices/rabbit/r1/run-pi400.sh "$stage/"
```

Copy the stage directory to a new directory on a Pi 400 with the matching
Qt 6.12 ARM64 runtime, QNX Screen, fonts and graphics libraries already installed.
Run `./run-pi400.sh --check-window --self-test` there. The script prepends the
local QML directory for this process only. Set MARATHON_QT_ROOT if the Qt
prefix differs from /data/qt612-qual. Other boards need their own platform,
font and library paths. Do not replace a vendor's system Qt installation.
