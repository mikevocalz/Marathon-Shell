# Microsoft Surface Duo 1 (Epsilon) — Marathon port plan

**Status: bring-up research and profile scaffold; not a bootable Marathon image.** This document records the external hardware work, the pieces Marathon already has, the missing integration, and a safe implementation sequence. Do not interpret a Linux port working on this phone as proof that Marathon works on it.

## Hardware identity

- Device: Microsoft Surface Duo, first generation; codename `epsilon`.
- SoC: Qualcomm Snapdragon 855 / SM8150; Adreno 640.
- Display: two independent 1350 × 1800 OLED panels, each with its own touch digitizer.
- Mainline Linux DT compatible: `microsoft,surface-duo`.
- Marathon manifests: `devices/microsoft/epsilon/device.toml`, `socs/sm8150.toml`.

## External resources and what to reuse

These are references and upstream sources, not code imported wholesale. Pin exact commits and record per-file licenses before vendoring or adapting code.

| Project / source | Useful work | Caveats |
|---|---|---|
| [Linux Duo Bench](https://github.com/brysonwf/linuxduobench) | Linux 6.19 patch series; SM8150 device tree; dual DSI panel; HID-over-SPI touch; Adreno 640; camera, audio, sensors, Wi-Fi/BT, modem, charging, suspend; Debian setup; RAM boot image. | README reports temporarily unmaintained after its test device was bricked. Validate every patch and build before use. |
| [OpenDuo1](https://github.com/zer0yu/openduo1) | Newer first-gen Duo integration and system/rootfs reference. | Distinct project; audit exact current source, license and boot method before reuse. |
| [OpenDuo1 kernel patches](https://github.com/zer0yu/linux-sm8150-epsilon) | Kernel patch lineage for SM8150 Epsilon. | Do not assume patches are compatible with Linux Duo Bench; compare bases and patch provenance. |
| [OpenDuo1 UI](https://github.com/zer0yu/openduo1-ui) | Dual-screen shell and interaction concepts. | Reuse design ideas, not another compositor as a replacement for Marathon's Qt shell. |
| [OpenDuo1 boot](https://github.com/zer0yu/openduo1-boot) | Boot manager / UEFI integration reference. | Audit boot chain independently; no permanent flashing in this port. |
| [Droidian Surface Duo](https://github.com/agentsco-lab/surfaceduo-droidian) | Halium/libhybris adaptation, kernel packaging, stock-device firmware discovery, hinge sensor work and gated safety tooling. | Vendor Android 11 HAL approach is a separate backend from mainline; don't mix its binary assumptions with mainline. |
| [Droidian safety guide](https://github.com/agentsco-lab/surfaceduo-droidian/blob/main/docs/SAFETY.md) | Device-specific recovery limitations and gated boot/flash practices. | No public EDL loader; a bad flash can be permanent. |
| [Matrix Duo](https://github.com/Matrix-Hardline/matrix-duo) | A complete Fedora-based OS reference: dual displays/touch, posture, audio, camera, suspend, USB-C display and desktop UX. | Its installer repartitions storage and resets Android. Do not use its installer or storage plan for Marathon. |
| [PostmarketOS Surface Duo](https://github.com/kygol304/PostMarketOS-Surface-DUO) | Existing vendor-kernel 4.14 integration, Phosh/phoc multi-display behavior and service recipes. | Old downstream kernel; reference only, not preferred long-term base. |
| [Microsoft Surface Duo OSS](https://github.com/microsoft/surface-duo-oss) | Microsoft-published kernel source and hardware documentation. | Archived; observe its license and source notices. |
| [Linux mainline device tree](https://linux.googlesource.com/linux/kernel/git/torvalds/linux/+/refs/heads/master/arch/arm64/boot/dts/qcom/sm8150-microsoft-surface-duo.dts) | Upstream board identity and device-tree baseline. | Mainline DTS alone does not provide a complete board image or userspace. |
| [Hingeboard](https://github.com/brysonwf/hingeboard) | Laptop posture / keyboard-on-one-panel interaction ideas. | Integrate through Marathon's layout contract, not as a replacement shell. |
| [Surface Duo UEFI package work](https://github.com/map220v/MU-sm8150pkg) | Qualcomm SM8150 boot-chain / UEFI research. | Not a QNX BSP and not proof of a ready-to-use Linux or QNX boot path. |

## Existing Marathon work

- [PR #23 — Duo simulator, native companion windows and Linux hinge input](https://github.com/mikevocalz/Marathon-Shell/pull/23) is merged.
- `docs/DUAL_SCREEN.md` provides a posture simulator, companion-window workflow, fold-layout contract and generic IIO hinge reader.
- `scripts/device/fold-layout.sh` accepts classified posture/geometry events.
- The current shell still documents one Qt window spanning two regions; it does **not** drive two independent DRM outputs.
- `scripts/device/hinge.py` only discovers a uniquely labelled Linux IIO angle channel. The Duo's SLPI sensor path needs a device-specific bridge/adapter and calibration.

## Required Marathon work

1. **Kernel backend:** prefer a maintained mainline LTS baseline after auditing the Linux Duo Bench and OpenDuo1 patch series. Keep vendor 4.14 only as an isolated compatibility experiment; do not make it the default. Record base commit, patch order, hashes, authorship and SPDX/license for every imported patch.
2. **Board boot:** add an ABL `fastboot boot` RAM-boot image builder and validation. The manifest's `fastboot-ramboot` method is intentionally non-installing. No `fastboot flash`, vbmeta changes, slot changes, GPT writes, bootloader relock or partition installer.
3. **Physical displays:** implement and validate two DRM/KMS connectors/CRTCs, per-panel modes, independent backlight/power/DPMS, hotplug/resume and compositor output mapping. The device-tree and panel drivers are kernel work; Marathon must consume the resulting outputs.
4. **Touch:** map each HID-over-SPI digitizer to the correct output, transform coordinates for rotation and folded postures, and test simultaneous touch.
5. **Posture:** bridge SLPI hinge/Hall/accelerometer events to a device service; publish a single atomic folding-feature update with correct bounds, orientation, posture and stale/lost-sensor reset behavior.
6. **Graphics:** validate Adreno 640 with Mesa Freedreno/Turnip on Marathon's Qt/Wayland stack; keep MSAA and optional effects disabled until measured.
7. **Device services:** integrate audio/mics, Wi-Fi, Bluetooth, modem, GNSS, battery/charging, cameras, haptics, suspend/wake and fingerprint only as each subsystem passes device tests. Firmware comes from the user's own device; don't redistribute proprietary blobs.
8. **Shell UX:** adapt the existing Qt/Tron shell to independent outputs and posture transitions. Keep companion apps, keyboard, task switcher, lock screen and dialogs panel-aware. Do not replace Marathon with the Rust/Smithay `item` compositor or another project's shell.
9. **Verification:** unit tests for manifest and adapters; build tests; boot logs; both-panel/touch/posture/rotation/suspend tests on real hardware. Mark every capability false until the Marathon integration itself passes.

## Kernel strategy

| Track | Use | Decision |
|---|---|---|
| Mainline | Linux Duo Bench / OpenDuo1 patch sets | Preferred. First reconcile kernel bases and current maintenance status, then select an LTS base and forward-port. |
| Vendor | Microsoft 4.14 + Droidian/Phosh/Matrix adaptations | Research and fallback only. It has broader existing device functionality but is obsolete and carries a long-term security burden. |

Do not combine patches from different kernel bases without rebasing and testing. Keep kernel patches in a separately reviewable, reproducible package rather than copying another distro's full rootfs.

## QNX feasibility — separate target, not the Linux port

The Surface Duo's Snapdragon 855 is AArch64-capable, and QNX SDP 8.0 supports AArch64 targets. That is **CPU/OS architecture compatibility, not board support**. QNX's published SDP 8.0 BSP documentation lists vendor families and a Qualcomm reference-hardware route that requires contacting Qualcomm or QNX; it does not list a Surface Duo 1 BSP. See [QNX SDP 8.0 BSP documentation](https://www.qnx.com/developers/docs/BSP8.0/com.qnx.doc.bsp.nav/topic/about.html), [QNX BSP library](https://qnx.software/en/developers/get-started/board-support-packages), and [QNX SDP 8.0.6 release notes](https://www.qnx.org/developers/docs/relnotes8.0/com.qnx.doc.release_notes/topic/8.0.6_prod_release_notes/8.0.6_rn.html).

Our React Native QNX runtime is an application/platform layer, not a Surface Duo QNX BSP. It can become a candidate app runtime **only after** a QNX system boots on the Duo and supplies working display, GPU, input, audio, networking and other required drivers. A real port would need a QNX startup/BSP, boot chain, interrupt controller/timer/clock/power setup, dual-panel display and touch drivers, GPU/Screen integration, audio, Wi-Fi/BT, modem, sensors, battery and suspend. Linux kernel drivers and Linux userspace services cannot simply be run on QNX; device-tree data, hardware documentation, firmware knowledge and protocol logic may inform new QNX drivers subject to their licenses.

**Recommendation:** keep QNX as a separately tracked research/bring-up target. First prove a minimal QNX 8 AArch64 image can RAM-boot and get serial/USB diagnostics on Epsilon. Then bring up one display and touch, then the second display and GPU. Do not promise that the current React Native QNX app stack runs on the Duo yet.

## Safety gates

- Preserve the stock Android installation and bootloader state.
- Use only documented RAM boot (`fastboot boot`) for initial bring-up.
- Never relock the bootloader or modify GPT, boot, vendor_boot, vbmeta or slot metadata.
- Do not ship an installer, flasher or destructive recovery workflow in this port.
- Test one kernel/device-tree change per boot cycle; keep serial/USB recovery notes and hashes.
- Stop if the exact hardware revision, bootloader state or image provenance is uncertain.
