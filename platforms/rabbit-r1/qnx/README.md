# Marathon QNX for Rabbit R1

See [security acceptance](SECURITY_ACCEPTANCE.md) for native image and device release evidence.

This directory builds the portrait Marathon shell and native R1 components. It uses the apps and shell resources from this checkout through the relative links under `src`. The development build is separate from the installed trial. It contains no flashing, slot selection or formatting commands.

## Desktop verification

Run from this directory with Qt 6 Quick, Python 3, CMake, Ninja and a C++20 compiler. Use build directories on the QNX drive. Keep the source links intact.

```sh
qt-cmake -S . -B build/host -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build/host
ctest --test-dir build/host --output-on-failure
bash tests/check-power.sh build/power
```

See [R1 display pacing](DISPLAY_PACING.md) for board timing counters.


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

## Marathon 2.0 on R1

Open Hub from the launcher or swipe right from the left edge of Home. Hub shows today's local events, recent notes, the next alarm and voice events. The Unread filter tracks missed calls for this session. Opening a missed-call row clears its count. The R1 shell does not ship the Linux notification bus, mail sync or weather service.

Settings uses the existing network, sound, clock, wheel, lock, power, side button and device status controls. The Phone row shows modem status. Use the wheel to select a row and press to activate it. On the lock screen, select Phone or Camera and then unlock within five seconds. The selector does not bypass the existing unlock gesture.

Phone reuses the Marathon Phone icon and Phone.js number formatting. Hold 0 for + and hold Delete to clear. The + button saves a number in People. Selecting a saved or recent number fills the dialer without placing a call. Saved numbers and outgoing attempts are capped at 30 each in the existing shell store. They follow the device's persistence setting. This is local storage, without Q25 address book sync.

### Voice integration status

Stock R1 service is data-only. This checkout supplies a single-call AT client and an optional duplex PCM bridge. The local board kit must supply the cellular driver, registration including IMS where required, and audio endpoints. No R1 carrier or audio route has been verified. Phone stays unavailable without a board provider. Do not rely on this build for emergency calling. The dialer accepts 5–15 digits with an optional leading plus. It excludes short codes and USSD.

VoicePort expects a dedicated, permission-restricted, raw character endpoint at `/dev/marathon-voice` on QNX. This is a new board contract. Publish it only with a working duplex voice path, voice-capable SIM, and exclusive modem ownership. No general UART probing. Nonblocking reads return EAGAIN when idle. The endpoint must support CPIN, CREG, CLCC, voice ATD, ATA and CHUP, acknowledge commands within five seconds and release outstanding calls on disconnect. Only the call list confirms active state. The adapter supports a single voice call. Host and capture sessions never open the device.

#### Using a local QNX board kit

The default build expects the board to route audio itself. For software routing, add the following flags to the QNX ARM64 configure command above. Set each variable to a distinct device path documented by the local board owner. Do not use a console, diagnostic port or shared modem.

```sh
-DR1_VOICE_AT="${VOICE_AT:?}" \
-DR1_VOICE_RADIO="${VOICE_RADIO:?}" \
-DR1_VOICE_HANDSET="${VOICE_HANDSET:?}"
```

The AT path must implement the same disconnect and registration contract described above. All three endpoints must be access-restricted character devices under /dev. On the R1, run `r1-voice-preflight` under the shell identity before opening Phone. It checks permissions and file types without opening any device. A zero exit code cannot confirm audio format or network service.

Both audio drivers must implement nonblocking, full-duplex, clock-matched 16 kHz mono signed 16-bit little-endian streams. Reads from the handset supply microphone samples. Writes play the downlink. Reads from the modem supply downlink samples. Writes send the uplink. The board owns gain, echo cancellation, safe output levels, clocking and exclusive routing. It must discard queued frames on close. The app playback worker alone cannot provide this interface.

The bridge opens only after a local dial or answer and matching active call status. Hold and hangup stop streaming. A stalled direction (500 ms), lost shell heartbeat (2 s) or stream error stops forwarding. At the next shell poll a failed stream closes the dedicated control channel. The board must release the call on close and independently enforce a watchdog for shell failure.

Run R1Voice on Linux for the pseudo-terminal fixture, R1Controls for the QML cases, and ScreenSession for shell integration. Before claiming live support, record the image ID and carrier, test incoming and outgoing calls with consenting test endpoints, verify audio both ways, verify remote and local release, and test signal loss and reboot. Never use an emergency number as a test endpoint.

### Wheel input

The wheel is the OCH1970 magnetic sensor, not a mouse wheel. CipherOS maps
the sensor's two directional events to D-pad navigation
([key layout](https://github.com/techyminati/android_device_rabbit_r1/blob/a012580bc5fe1781d7718d0567ce8fea753d9595/configs/keylayout/och1970_holl_key.kl)).
R1 Escape's GSI instead maps them to volume
([key layout](https://github.com/RabbitHoleEscapeR1/device_rabbit_r1/blob/a555219d570002df5e68c1d0e9358a64b87d7adf/keylayout/och1970_holl_key.kl)).
The [haretic driver](https://github.com/haretic/android-kernel-mt6765-rabbitr1/blob/e42080cd962bd07dab4475663e35740c281505d6/drivers/input/misc/och1970.c)
keeps partial turns, reports each completed step and polls faster while moving.

Marathon borrows the behavior rather than porting an Android driver. The QNX
reader keeps 30° steps, polls every 50 ms at rest and 20 ms while turning,
and delivers bounded bursts one detent at a time. It leaves sensor mode and
the side-button paths unchanged. Gallery uses the wheel to select albums and
thumbnails, then turn through the open album. Notes and Calendar scroll only
their content viewport; the active keyboard keeps its cursor behavior and
Quick Settings keeps its volume control.

Host CTest `R1Wheel` covers both directions, fast and slow turns, wraparound,
invalid reports, and pause/reversal behavior. The shell self-test exercises
Gallery wheel focus and selection. On-device validation should include quick
turns, reversals, a pause mid-turn, and Gallery, Notes and Calendar. Host
success does not establish R1 sensor or display timing.
