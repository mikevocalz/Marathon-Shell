# Marathon QNX for Rabbit R1

This directory builds the portrait Marathon shell and native R1 components. It uses the apps and shell resources from this checkout through the relative links under `src`. The development build is separate from the installed trial. It contains no flashing, slot selection or formatting commands.

## Desktop verification

Run from this directory with Qt 6 Quick, Python 3, CMake, Ninja and a C++20 compiler. Use build directories on the QNX drive. Keep the source links intact.

```sh
qt-cmake -S . -B build/host -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build/host
ctest --test-dir build/host --output-on-failure
bash tests/check-power.sh build/power
```

When Qt's `qmltestrunner` is installed, CTest includes `R1Controls`. It checks the shell and browser buttons, both keyboard orientations, rapid layout changes, focus changes, canceled touches and Backspace. The power fixture exercises the board polling loop with simulated input and counts reset calls without resetting a device.

To check the display handoff offline, run `python3 tests/check-display.py "$STOCK_LK_IMG"` with an unmodified R1 v0.8.293 LK image. The test builds both raster bit orders in a temporary directory. After QNX presents its first nonblank frame, the physical display worker checks for the live 480 × 640 framebuffer and one inherited layer above it in the loader display reservation. If this exact composition is stable, it clears only the secondary source enable bit. On other layouts it checks for the complete known text raster in auxiliary display memory. A match clears only the printed cells, using the unobstructed margin as the transparent value. The tests use mock display registers, real font data, two pitches and both opaque and transparent character backgrounds. The bootloader warning during startup and the device's unlock state stay unchanged.

The six CTest suites cover the shell, MMKV reopening through modeled storage, journal recovery, sparse image generation, Wi-Fi results and camera reconnection. The power test substitutes simulated system calls. The board tests also require libfdt, sanitizers, the R1 device tree and a matching amplifier profile supplied locally. Set `FDT_PREFIX` if libfdt is outside the compiler's search path.

```sh
bash tests/check-board.sh build/board "$R1_DTB" "$AMP_FILE"
python3 tools/prepare-userdata.py build/host/src/devices/qnx/storage/mmkv-reopen build/empty.img
```

The image command creates a new, empty sparse file and refuses to replace an existing path. The logical size is 115,361,153,024 bytes. It is only for the verified R1 layout. Applying it can destroy Rabbit data. It does not securely erase the device. See [MMKV and the journal](src/devices/qnx/storage/README.md).

## QNX ARM64

Source the QNX SDP 8 environment and use the matching AArch64 Qt kit. The tested kit used Qt 6.12. The optional driver archive requires the verified factory AW87390 profile, libfdt, libcrypto and zlib. The profile generator checks the complete file digest before extracting the two tables. Keep firmware, device data, toolchains and generated output outside Git.

```sh
"$QNX_QT/bin/qt-cmake" -S . -B build/qnx -G Ninja \
  -DQT_HOST_PATH="$QT_HOST_PATH" -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_SKIP_RPATH=ON -DR1_AMP_PROFILE="$AMP_FILE" -DMARATHON_INTERNAL=ON
cmake --build build/qnx
```

The shell is `src/devices/qnx/marathon-screen` in the build tree. The clock service watches the network interface and attempts time synchronization after a usable IPv4 address appears. The board image separately needs io-sock, ntpdate, QNX Screen, Qt libraries and plugins including QtQuick.Window, a compatible startup, a session service and board handoff. A successful build alone does not supply a network interface.

## Tiles and browser

Swipe up to minimize an app. Select its tile to reopen it, tap × to close it or use Close all. Browser keeps its title and address for the tile and releases its page process when minimized. Reopening it reloads the URL. Closing it clears the tile metadata. Only saved bookmarks enter the shell's MMKV record. Unsaved forms and navigation history are session data.

The [browser build](src/devices/qnx/browser/README.md) uses the React Native QNX Marathon target for navigation and bookmarks. The development image uses a separate QuickJS process for page scripts. See [Chromium port](chromium/README.md) for the separate Blink and V8 build.

## SailTube

[SailTube](../../../apps/sailtube/README.md) is a React Native app with its own runtime. To include it, build its bundle and pass it to the exporter that prepares the browser controls. The framework build needs `RNQNX_ENABLE_NITRO_QT_DISPATCHER=ON`, `RNQNX_ENABLE_TEXT_INPUT_CONTRACT=ON` and Qt Multimedia.

```sh
node apps/sailtube/bundle.cjs "$RNQNX" "$TRON" "$OUT/sailtube"
python3 "$browser/react/export-sdk.py" "$RNQNX_BUILD" "$OUT/fabric" \
  --sailtube "$OUT/sailtube/SailTube.hbc" --framework "$RNQNX"
```

The image then also needs `/qt/SailTube.hbc`, Qt Multimedia and its FFmpeg plugin. Without the option the shell has no SailTube tile. This export has not been run against a QNX SDK yet.

While a video moves, the shell presents a frame every second timer tick, about 31 a second, and holds the lock timer and the panel's dimmer. App sound goes to the audio worker through `/marathon-pcm-v1`. The worker plays it only on request, stops after two seconds without samples, and gives an alarm priority.

## Hardware integration limits

`libmarathon-r1.a` contains the native workers. `board-link` checks whole-archive symbol resolution. It does not start services. Start each worker only after the board owner supplies its verified resources. Keep grants pinned through worker shutdown and retain quarantined DMA allocations until recovery.

- Sound requires exclusive clocks, noncached audio SRAM, the correct mux, I2C0 and independent amplifier cutoff. Run the audio worker in the same process as the side key and battery code so all three use one WACS2 lock. The microphone path requires explicit consent, serialized access and a recording client.
- Camera requires the motor and its home reference, power and thermal checks, clocks, I2C2, M4U, a DMA pool and interrupt ownership. The HI846 tables match the 379 initial and 39 preview register pairs in Rabbit's four-lane sensor source at commit `8167c8c1087f057d2ef302fc93b47554291687ec` in `rabbit-hmi-oss/android_kernel_rabbit_mt6765`.
- Passive Wi-Fi discovery requires a powered, calibrated radio and working DMA queues. Association, authentication, the io-sock data interface and address configuration remain open.
- Settings → Device status reads storage, link, time, battery and service state while visible and unlocked. A service can report availability before a physical operation is verified. The status page does not start a scan, move the camera, record or play audio.

Keep Rabbit recovery available. The factory bootloader and slot A remain the recovery path for the trial. Replacing shared userdata needs a separate backup and wipe decision. Never mark slot B successful based on host or guest tests.
