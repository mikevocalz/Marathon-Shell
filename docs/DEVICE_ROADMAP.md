# Marathon device roadmap

Use [Device support](DEVICE_SUPPORT.md) for current Linux images, install guides
and minimum hardware. This page tracks proposals for Marathon 2.0. A proposal
does not register a build target, change a default or qualify a device.

## Where to start

| Goal | Starting point |
| --- | --- |
| Build a listed Linux image | [Build guide](BUILDING.md) and the device's install guide |
| Add a Linux board | [Porting checklist](PORTING.md) and [device overlays](DEVICE_OVERLAYS.md) |
| Preview the R1 shell on a host | [R1 preview](../devices/rabbit/r1/BRINGUP.md) |
| Inspect the separate R1 QNX project | [R1 CMake project on local/marathon-qnx](https://github.com/mikevocalz/Marathon-Shell/tree/local/marathon-qnx/platforms/rabbit-r1/qnx) and [firmware findings](https://github.com/mikevocalz/react-native-qnx/blob/main/docs/getting-started/rabbit-r1.md) |
| Evaluate a small accessory | [Companion devices](#companion-devices) |

## Board support and application runtime

Today the Linux build reads `devices/<vendor>/<codename>/device.toml`
and shared traits in `socs/<soc>.toml`. The Q25 and MP01 share MT6789
silicon but have different displays. Keep panel, keyboard and power decisions
on the board that supplies them.

[Backend selection](https://github.com/mikevocalz/Marathon-Shell/pull/109)
would track each board and operating system independently. Marathon would
own production startup, drivers, system services, recovery and images.
[React Native QNX #354](https://github.com/mikevocalz/react-native-qnx/pull/354)
keeps Fabric, Hermes, Yoga, Qt rendering, Nitro and standalone developer
runners usable without a Marathon checkout. The R1 migration depends on
matching the existing firmware inspection and startup tests before switching
image assembly.

| Proposed work | What needs verification |
| --- | --- |
| [Shared MediaTek startup](https://github.com/mikevocalz/Marathon-Shell/pull/111) | Share memory parsing and diagnostics only after checking board identity. Validate interrupt, timer and serial configuration per SoC. |
| [Rabbit R1 · MT6765](https://github.com/mikevocalz/Marathon-Shell/pull/112) | Capture physical QNX startup, then test panel orientation, touch, wheel and resume. |
| [Zinwa Q25 · MT6789](https://github.com/mikevocalz/Marathon-Shell/pull/113) | Preserve the Linux update path. Verify QNX storage, keyboard, trackpad, radios and two-way call audio separately. |
| [Echo Show 5 · Cronos](https://github.com/mikevocalz/Marathon-Shell/pull/114) | Confirm the 2021 second-generation board, candidate MT8163, firmware, recovery and 64-bit handoff before testing display, microphone mute and audio. Other Echo models remain separate. |
| [Broadcom and other families](https://github.com/mikevocalz/Marathon-Shell/pull/115) | Test Pi 5 HDMI, CM5 panel and Pi 4 compatibility independently. Keep existing NXP, Allwinner and Qualcomm Linux records intact. |

## DeviceProfile and Marathon Home

The shell reads generated traits from `/etc/marathon/device-profile.conf`.
[DeviceProfile #110](https://github.com/mikevocalz/Marathon-Shell/pull/110)
proposes two independent choices. The resource tier limits memory, caches,
workers and background services. The form factor controls layout and input.
For example, a 1 GB Cronos experiment could combine `ultra-light` with
`smart-display`. These names are design examples. Keep the current manifest
keys and Linux minimums until the schema and runtime support them.

[Marathon Home #117](https://github.com/mikevocalz/Marathon-Shell/pull/117)
uses a 960 × 480 landscape preview and an 800 × 800 circular preview.
Check that a timer still works offline, Back restores focus, mute interrupts
the listening animation and reduced motion leaves a visible status.
A round accessory changes its own layout without changing the host display.

## Companion devices

The [candidate list](https://github.com/mikevocalz/Marathon-Shell/pull/108)
covers accessories that communicate with a Marathon host. Each needs its own
firmware or a supported vendor interface. None has a Marathon installation image.

| Candidate | First interaction to test |
| --- | --- |
| AIPI Lite EVO | Confirm the revision and pairing interface before testing voice replies. |
| Meta Muse Charm | Confirm that a third-party host can pair through an authorized interface. |
| Waveshare ESP32-S3-Touch-AMOLED-1.75C | Hold to talk, release to stop, then check the microphone indicator. |
| M5Stack CoreS3 with the [Nova](https://github.com/SammyJ3000/nova) concept | Dismiss a kitchen timer once, even after a reconnect. |
| [Espressif ESP-Mosaico](https://docs.espressif.com/projects/esp-dev-kits/en/latest/esp32s31/esp-mosaico/index.html) (ESP32-S31) | Show a host timer on the square display. Pause it by touch, reconnect and verify the state matches the host without replaying the tap. |
| ESP32-S3 AI camera | Identify the board and sensor. Require permission and a visible capture indicator for each requested snapshot. |
| Waveshare 3.4-inch round DSI display with Raspberry Pi | The Pi runs the client. Verify panel output, touch mapping and circular safe areas. |

[Companion services #119](https://github.com/mikevocalz/Marathon-Shell/pull/119)
separates pairing from microphone and camera consent. Stop capture on mute,
disconnect or revocation. Test simultaneous peers and stale events after
reconnection. A revoked peer must enroll again.

## Implementation and release checks

- For React Native screens, follow Expo Router navigation patterns where the
  QNX port supports them. Keep credentials and live handles out of route
  parameters. Apply Software Mansion's reduced-motion guidance and profile
  release builds using Callstack's distinction between JS and native work.
- For native APIs, follow Margelo's API design, Nitro v1 and C++ guidance.
  Read cached values synchronously, move hardware I/O off the UI thread
  and release subscriptions on teardown. Keep board startup independent
  of JavaScript. See the [native review guidance](https://github.com/mikevocalz/react-native-qnx/blob/main/docs/platform-modernization/SKILLS.md).
- [Qualification #118](https://github.com/mikevocalz/Marathon-Shell/pull/118)
  separates host tests, cross-builds, VM boots and physical results.
  Record the revision, image digest, board, skipped tests and logs. Report
  actual panel presentation separately from JS and Qt processing.
- [Image and recovery #116](https://github.com/mikevocalz/Marathon-Shell/pull/116)
  requires matching the board, revision, OS and channel before an update.
  Test interrupted installation and recovery with user data intact before
  enabling unattended updates on a new backend.
