# Microsoft Surface Duo 1 (Epsilon) — Marathon port plan

**Status: bring-up research and profile scaffold; not a bootable Marathon image.** This document records the external hardware work, the pieces Marathon already has, the missing integration, and a safe implementation sequence. Do not interpret a Linux port working on this phone as proof that Marathon works on it.

## Hardware identity

- Device: Microsoft Surface Duo, first generation; codename `epsilon`.
- SoC: Qualcomm Snapdragon 855 / SM8150; Adreno 640.
- Display: two independent 1350 × 1800 OLED panels, scanned by one SPI touch controller that reports each screen separately.
- Mainline Linux DT compatible: `microsoft,surface-duo`.
- Marathon manifests: `devices/microsoft/epsilon/device.toml`, `socs/sm8150.toml`.

## Prior art

[SURFACE_DUO_1_PRIOR_ART.md](research/SURFACE_DUO_1_PRIOR_ART.md) lists every project found, its revision and license, what to take for each subsystem and what remains to be written. Check it before starting any driver or service.

## Existing Marathon work

- [PR #23 — Duo simulator, native companion windows and Linux hinge input](https://github.com/mikevocalz/Marathon-Shell/pull/23) is merged.
- `docs/DUAL_SCREEN.md` provides a posture simulator, companion-window workflow, fold-layout contract and generic IIO hinge reader.
- `scripts/device/fold-layout.sh` accepts classified posture/geometry events.
- The current shell still documents one Qt window spanning two regions; it does **not** drive two independent DRM outputs.
- `scripts/device/hinge.py` only discovers a uniquely labelled Linux IIO angle channel. The Duo's hinge is a sensor-DSP sensor read through libssc, so it needs a small bridge into `fold-layout.sh stream`.

## Required Marathon work

1. **Kernel backend:** package Linux 7.3 longterm with the SurfaceDuoLinux 29-patch series as the base. Add call-audio and modem patches from Linux-duo one group at a time. Record base commit, patch order, hashes, authorship and SPDX/license for every imported patch.
2. **Board boot:** add an ABL `fastboot boot` RAM-boot image builder and validation. The manifest's `fastboot-ramboot` method is intentionally non-installing. No `fastboot flash`, vbmeta changes, persistent slot changes, GPT writes, bootloader relock or partition installer.
3. **Physical displays:** implement and validate two DRM/KMS connectors/CRTCs, per-panel modes, independent backlight/power/DPMS, hotplug/resume and compositor output mapping. The device-tree and panel drivers are kernel work; Marathon must consume the resulting outputs.
4. **Touch:** use the in-kernel `surface-duo-touch` driver, map each of its two input devices to the correct output, transform for rotation and folded postures, and test simultaneous touch.
5. **Posture:** bridge SLPI hinge/Hall/accelerometer events to a device service; publish a single atomic folding-feature update with correct bounds, orientation, posture and stale/lost-sensor reset behavior.
6. **Graphics:** validate Adreno 640 with Mesa Freedreno/Turnip on Marathon's Qt/Wayland stack; keep MSAA and optional effects disabled until measured.
7. **Device services:** integrate audio/mics, Wi-Fi, Bluetooth, modem, GNSS, battery/charging, cameras, haptics, suspend/wake and fingerprint only as each subsystem passes device tests. Firmware comes from the user's own device; don't redistribute proprietary blobs.
8. **Shell UX:** adapt the existing Qt/Tron shell to independent outputs and posture transitions. Keep companion apps, keyboard, task switcher, lock screen and dialogs panel-aware. Do not replace Marathon with the Rust/Smithay `item` compositor or another project's shell.
9. **Verification:** unit tests for manifest and adapters; build tests; boot logs; both-panel/touch/posture/rotation/suspend tests on real hardware. Mark every capability false until the Marathon integration itself passes.

## Kernel strategy

| Track | Use | Decision |
|---|---|---|
| Mainline 7.3 longterm | SurfaceDuoLinux `patches-7.3.8`, then selected Linux-duo patches | Preferred. All 29 and all 85 patches apply to their tagged kernels; neither has been built here. |
| Vendor | Microsoft 4.14 + Droidian/Phosh/Matrix adaptations | Research and fallback only. It has broader existing device functionality but is obsolete and carries a long-term security burden. |

Do not combine patches from different kernel bases without rebasing and testing. Keep kernel patches in a separately reviewable, reproducible package rather than copying another distro's full rootfs.

## QNX feasibility — separate target, not the Linux port

The Surface Duo's Snapdragon 855 is AArch64-capable, and QNX SDP 8.0 supports AArch64 targets. That is **CPU/OS architecture compatibility, not board support**. QNX's published SDP 8.0 BSP documentation lists vendor families and a Qualcomm reference-hardware route that requires contacting Qualcomm or QNX; it does not list a Surface Duo 1 BSP. QNX has listed the related SA8155P with Adreno 640 for SDP 7.1; see the [QNX notes](research/SURFACE_DUO_1_PRIOR_ART.md#qnx). See [QNX SDP 8.0 BSP documentation](https://www.qnx.com/developers/docs/BSP8.0/com.qnx.doc.bsp.nav/topic/about.html), [QNX BSP library](https://qnx.software/en/developers/get-started/board-support-packages), and [QNX SDP 8.0.6 release notes](https://www.qnx.org/developers/docs/relnotes8.0/com.qnx.doc.release_notes/topic/8.0.6_prod_release_notes/8.0.6_rn.html).

Our React Native QNX runtime is an application/platform layer, not a Surface Duo QNX BSP. It can become a candidate app runtime **only after** a QNX system boots on the Duo and supplies working display, GPU, input, audio, networking and other required drivers. A real port would need a QNX startup/BSP, boot chain, interrupt controller/timer/clock/power setup, dual-panel display and touch drivers, GPU/Screen integration, audio, Wi-Fi/BT, modem, sensors, battery and suspend. Linux kernel drivers and Linux userspace services cannot simply be run on QNX; device-tree data, hardware documentation, firmware knowledge and protocol logic may inform new QNX drivers subject to their licenses.

**Recommendation:** keep QNX as a separately tracked research/bring-up target. First prove a minimal QNX 8 AArch64 image can RAM-boot and get serial/USB diagnostics on Epsilon. Then bring up one display and touch, then the second display and GPU. Do not promise that the current React Native QNX app stack runs on the Duo yet.

## Safety gates

- Preserve the stock Android installation and bootloader state.
- Use only documented RAM boot (`fastboot boot`) for initial bring-up.
- Never relock the bootloader, enroll a custom key, or write GPT, boot, vendor_boot, dtbo or vbmeta.
- `fastboot --set-active=a` is allowed only immediately before `fastboot boot`, which the Duo refuses without it. Other ports report that the selection does not survive a reboot. Record `fastboot getvar current-slot` before and after, and stop if it persists. Never change slots from Linux.
- Do not use plain `reboot` from Linux; other ports report that it hangs.
- Watch both battery temperatures during any charging test.
- Do not ship an installer, flasher or destructive recovery workflow in this port.
- Test one kernel/device-tree change per boot cycle; keep serial/USB recovery notes and hashes.
- Stop if the exact hardware revision, bootloader state or image provenance is uncertain.

## Skills, rosters and agents

### Skills

Load the skill before the work it covers and keep its output with the change. These are guidance, not dependencies to add to the shell or image.

| Skill | Use here | Output |
|---|---|---|
| Margelo [`cpp`](https://github.com/margelo/react-native-skills/blob/d774c5108c38ecf33dd9ecef5c55ee699ce268d0/skills/cpp/SKILL.md) | Compositor outputs, touch mapping, sensor bridge | Ownership and thread notes, native tests |
| Margelo [`api-design`](https://github.com/margelo/react-native-skills/blob/d774c5108c38ecf33dd9ecef5c55ee699ce268d0/skills/api-design/SKILL.md) | Posture and output contracts | Call-site review with failure and cleanup cases |
| Margelo [`build-nitro-modules`](https://github.com/margelo/react-native-skills/blob/d774c5108c38ecf33dd9ecef5c55ee699ce268d0/skills/build-nitro-modules/SKILL.md) | Only for a React Native client that reads posture | Spec, generated code and lifecycle test in the client project |
| Callstack [`react-native-best-practices`](https://github.com/callstackincubator/agent-skills/blob/59e9d17446a248b21d86f078fcd0bd2d36db1ca4/skills/react-native-best-practices/SKILL.md) | Same client only | Measured startup and frame results |
| [everything-claude-code](https://github.com/WorldFlowAI/everything-claude-code/tree/432485ba6b92c14fb357276a98957f348bcff9ee) `security-review`, `tdd-workflow`, `verification-loop` | Firmware import, manifest and bridge | Findings, failing test first, check log |
| [no-ai-slop](https://github.com/petergyang/no-ai-slop/tree/000650b156983f5159695b441477f4e63b25dc85) | Docs, comments and PR text | Edited text |

Design skills run in this order. They come from Claude's design and engineering plugins, so confirm they are available in the session first.

| Step | Skill | Output |
|---|---|---|
| 1 | `user-research` | One-hand, two-hand, laptop and folded-back tasks to support |
| 2 | Mobbin, once per screen | Inspected links for lock, home, two-app view, keyboard, task switcher, quick settings and Settings |
| 3 | `design-system` | Marathon and Keel roles used, with gaps |
| 4 | `ux-copy` | Labels for moving apps between screens, and sensor-loss messages |
| 5 | `frontend-design` | Layout for each posture around the 84 px hinge |
| 6 | `accessibility-review` | Target size, contrast, reach and focus order on both screens |
| 7 | `design-critique` | Ranked issues before code |
| 8 | `design-handoff` | Geometry, states and transitions for each posture |
| 9 | `code-review` | Findings on the finished change |

Mobbin covers apps and websites, not dual-screen operating systems. Use it for content structure and PR #23 for fold behaviour.

### Engineering roster

Names mark whose published work sets the bar. They are not contributors to Marathon and imply no endorsement. Kernel and U-Boot roles are from the `MAINTAINERS` files in Linux v7.3.8 and U-Boot `904d52b`.

| Area | People |
|---|---|
| Qualcomm SoC and device trees | Bjorn Andersson, Konrad Dybcio |
| Adreno and MSM display | Rob Clark, Dmitry Baryshkov, Akhil P Oommen |
| FastRPC and Qualcomm audio | Srinivas Kandagatla |
| Charger and Snapdragon U-Boot | Casey Connolly, Neil Armstrong |
| Camera and UFS | Bryan O'Donoghue, Manivannan Sadhasivam |
| Sensor DSP access | Dylan Van Assche, author of libssc |
| HID over SPI | Dmitry Antipov, Jingyuan Liang, Angela Czubak |
| Surface Duo ports | Bryson (Linux Duo Bench), atzandrew (SurfaceDuoLinux), Macieqowski (Linux-duo), zer0yu (OpenDuo1), Gustave Monce (Duo UEFI) |
| Qt Quick and Qt internals | Lars Knoll, Ulf Hermann, Shawn Rutledge |
| Nitro and JSI, client work only | Marc Rousavy |
| Marathon | Patrick Quinn |

### Design and agency roster

| Group | Reference | Lesson |
|---|---|---|
| Designers | [Ralf Groene](https://www.fastcompany.com/90538955/the-many-sides-of-microsofts-two-screen-suface-duo-phone), chief designer, and [Scott Schenone](https://wallpaper.com/technology/microsofts-surface-duo-says-that-two-screens-are-twice-as-good-as-one), Surface mobile design | Treat the hinge as part of the interface |
| Design agency | The Astonishing Tribe (TAT); see [design influences](https://github.com/mikevocalz/Marathon-Shell/blob/local/marathon-qnx/docs/v2/DESIGN_INFLUENCES.md) | Direct manipulation and continuity between panes |
| Development agencies | [Linaro](https://www.linaro.org/) for Qualcomm mainline, [KDAB](https://www.kdab.com/) for Qt, [Margelo](https://margelo.com/) and [Callstack](https://www.callstack.com/) for native clients | Upstream first, measured changes |

### Agent lanes

Each lane is a separate subagent with its own files. A reviewer that wrote none of the code checks each result.

| Lane | Owns | Done when |
|---|---|---|
| Kernel | `linux-surface-duo` package | Builds from pinned sources with a provenance list |
| Boot | RAM-boot image target | Image passes size and device-tree checks; no write command exists |
| Posture | libssc bridge | Recorded samples produce the expected fold events, including sensor loss |
| Displays | Two compositor outputs and touch mapping | Simulator tests pass, then both panels on hardware |
| Experience | Posture layouts | Design steps 1 to 8 are complete |
| QNX | Startup research | Supplier answer recorded; no Linux code reused as a driver |
| Review | Licenses, safety and evidence | Every capability set to true links to a device test |
