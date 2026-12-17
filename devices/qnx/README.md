# Marathon on QNX Screen

This target runs as an ordinary Qt Quick window on the existing QNX desktop.
It shares the Marathon calculator engine, Notes store operations, calendar
logic, clock formatting, launcher and overview math, wheel shortcuts, icons,
wallpaper, focus plate and English keyboard layout. The Screen session owns
its application views. It does not run the Linux Wayland compositor, Keel
runner, Rust services or third-party packages.

## Build and run

Source the QNX SDP environment. Set QNX_QT to the target Qt prefix and
QT_HOST_PATH to the corresponding host Qt tools. The kit must include Quick,
Qml, the Qt build tools and its original toolchain file. Use CMake and Ninja.

```sh
devices/qnx/build.sh /path/to/output
```

Extract Marathon-Screen-QNX.tar.gz in a new directory on the Pi 400. The
launcher expects the matching installed ARM64 Qt 6.12 runtime including
QtQuick, QtQml, QNX QPA and SVG, DejaVu fonts and the Pi graphics libraries.
Use MARATHON_QT_ROOT to override /data/qt612-qual. The archive supplies the
QtQuick.Window compatibility plugin locally. System libraries and boot
configuration stay unchanged.

```sh
./run-pi400.sh --self-test --capture
./run-pi400.sh
```

The test uses temporary storage, injects Qt key events, exercises the touch
key handlers and takes a frame from this window only. The optional capture
writes marathon-home.png in the current directory. Terminal launching is
disabled in tests. The Terminal tile appears when /system/bin/st is executable.

Use Up, Down and Return to choose an app. Escape saves a note or returns home.
Recent reopens built-in pages. Notes save on Ctrl+S, Save, navigation or
normal window close. Calendar adds all-day local events. Settings changes
the clock format and closes the session. Data is private to the current user
at ~/.local/share/marathon-screen/data.json. A single writer lock protects
the file, writes use QSaveFile, and unknown versions are left untouched.
The local store has a 4 MiB limit. No account sync or system alarm is implied.

## Host regression

```sh
qt-cmake -S devices/qnx -B build/screen-host -DMARATHON_HOST_TEST=ON
cmake --build build/screen-host
ctest --test-dir build/screen-host --output-on-failure
```
