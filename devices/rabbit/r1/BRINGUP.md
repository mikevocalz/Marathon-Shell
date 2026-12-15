# Rabbit R1 shell preview

This is a Qt host fixture and an opt-in Marathon Linux QEMU profile.
There is no R1 boot image, Android APK or QNX BSP here. Keep the factory
bootloader locked. The emulator disk belongs to QEMU only.

![Qt input fixture](preview.png)

## Try it without a phone

From the repository root with Qt 6 Quick and SVG support installed, run
`qml devices/rabbit/r1/Preview.qml` (or `pyside6-qml devices/rabbit/r1/Preview.qml`).
Up and Down simulate wheel detents. Return selects an app. Tap an icon
to select it directly. Esc or a tap returns from the sample screen.
The fixture uses Marathon icons and the same wheel logic as the shell.
It shows names instead of executing apps.

For the real shell on a configured [Linux builder](../../../docs/BUILDING.md),
run `scripts/qemu/rabbit-r1.sh --boot` with a single-root QEMU build.
Use `--boot-only` only after rebuilding with these changes. This shares
the normal QEMU disk. With a locally built shell, use
`MARATHON_DEVICE_ID=rabbit-r1 MARATHON_FORCE_DPI=180 ./run.sh`.
Complete setup and unlock. On an app page turn through the filtered apps,
including the last partial page. Return activates the highlighted tile.
Use normal touch navigation for Back, Hub, Frames and system prompts.
Check that locking, editing and opening search disable wheel shortcuts.
Confirm that the normal QEMU launcher still uses its phone layout.

## What needs device evidence

The 640 × 480 landscape canvas and 180 UI DPI are preview choices.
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
