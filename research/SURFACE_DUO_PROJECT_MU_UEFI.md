# Project Mu / Andromeda UEFI research for Surface Duo 1

**Decision: investigate as an optional boot-chain reference. Do not make it a dependency of the first Linux bring-up, and do not flash it to the device as part of this PR.**

## Why this repository matters

[WOA-Project/mu_andromeda_platforms](https://github.com/WOA-Project/mu_andromeda_platforms) contains a Project Mu AArch64 UEFI implementation for the first-generation Microsoft Surface Duo (Epsilon / SM8150) and Surface Duo 2. Its README reports UEFI and Windows ARM64 bootability for Epsilon. The repository explicitly warns that it is device-specific and must not be assumed to work on other devices that share the SoC.

This is unusually relevant prior art because it targets the exact board, rather than a generic Snapdragon 855 development platform.

Primary references:
- [Project Mu Andromeda platforms](https://github.com/WOA-Project/mu_andromeda_platforms)
- [Project README and compatibility matrix](https://github.com/WOA-Project/mu_andromeda_platforms/blob/main/README.md)
- [Epsilon UEFI build script](https://github.com/WOA-Project/mu_andromeda_platforms/blob/main/build_uefi_epsilon.sh)
- [Epsilon BootShim build script](https://github.com/WOA-Project/mu_andromeda_platforms/blob/main/build_bootshim_epsilon.sh)
- [Epsilon boot-image build script](https://github.com/WOA-Project/mu_andromeda_platforms/blob/main/build_boot_epsilon.sh)
- [Surface Duo developer guides](https://github.com/WOA-Project/SurfaceDuo-Guides)
- [Surface Duo UEFI releases](https://github.com/WOA-Project/SurfaceDuo-Releases/releases)

## Hardware initialization documented upstream

The Project Mu README lists the following support areas for its supported targets:
- Low-speed I/O: I2C, SPI, GPIO, SPMI and pinmux/TLMM.
- Power management: PMIC and Qualcomm Resource Power Manager (RPM).
- High-speed firmware/HLOS storage: UFS 3.1.
- Peripherals: HID-over-SPI touchscreen and side-band buttons through TLMM/PMIC GPIO.
- Display framebuffer.

Treat this as a list of capabilities in that UEFI project, not proof that Marathon's Linux kernel or compositor already supports those devices. The implementation and exact Epsilon-specific paths must be inspected before adapting anything.

## Files and code paths to inspect

- Epsilon platform package and board configuration: inspect the platform directories and their DSC/FDF/INF files to understand which drivers and protocols are selected for this board.
- `build_uefi_epsilon.sh`: understand the Epsilon-specific build target and its dependency graph.
- `build_bootshim_epsilon.sh`: inspect how the project creates the BootShim payload.
- `build_boot_epsilon.sh`: inspect how the UEFI payload is wrapped into an Android-style boot image.
- `ImageResources/Epsilon/`: inspect board-specific payloads, DTB, ramdisk and generated-image inputs; do not copy proprietary blobs or generated binaries into Marathon without provenance and redistribution review.
- `SurfaceDuo-Guides`: use its device-specific recovery, boot and installation documentation to understand bootloader behavior and recovery constraints.

The upstream README says the build environment is x86_64 Linux, with the documented toolchain and dependencies. Do not assume that building on the phone, macOS, or an ARM64 workstation is supported by this project.

## What Marathon can learn

1. **Board-specific initialization order:** map Epsilon's UEFI driver sequence and protocols to a hardware bring-up checklist for Linux.
2. **Boot-chain behavior:** document the relationship between the stock bootloader, BootShim, UEFI payload and OS image. Keep this as research until a safe, reproducible RAM-boot path is proven.
3. **Memory and device handoff:** compare the UEFI memory map and device-tree handoff with the Linux kernel's expectations; record reservations, framebuffer ownership and firmware handoff requirements.
4. **Peripheral discovery:** use the platform code as a reference when validating I2C/SPI/GPIO/PMIC/UFS and HID-over-SPI behavior.
5. **Recovery knowledge:** use the developer guides to document safe recovery and device-state checks before any physical testing.

## What must not be assumed or copied blindly

- Windows ARM64 bootability is not Linux bootability.
- UEFI framebuffer output is not accelerated Adreno graphics, dual-output DRM/KMS, or a Wayland/Qt compositor implementation.
- Windows-oriented ACPI tables, protocols and drivers are not Linux drivers. Linux device-tree and kernel integration still need their own implementation and validation.
- The listed UEFI capabilities do not prove that all hardware is initialized in a way Linux can consume.
- The Epsilon boot-image script wraps a UEFI payload with an Android-style boot image and includes Android-specific command-line parameters. This is useful evidence about one boot path, not a ready-made Marathon Linux image builder.
- Do not import binary firmware, generated payloads, device keys, or other non-source artifacts without checking origin, licensing and redistribution rights.
- The repository is BSD-2-Clause according to its README. Verify the license on every submodule, dependency, generated artifact and file before copying code into Marathon.

## Recommended integration strategy

**Phase A — read-only audit**
- Pin the exact upstream commit SHA and record it in the research log before relying on implementation details.
- Inventory Epsilon-specific platform files, driver modules, protocols, memory reservations and build dependencies.
- Trace the UEFI -> BootShim -> boot-image path and identify which parts are Windows-specific.
- Compare board initialization with the Linux Duo Bench / OpenDuo1 device trees and kernel drivers.
- Record source paths, license headers, authorship and provenance for every candidate adaptation.

**Phase B — Linux-first boot validation**
- Keep the existing stock-bootloader `fastboot boot` RAM-boot strategy as the default bring-up path.
- Build a reproducible Linux kernel + initramfs + Epsilon DTB image independently of Project Mu.
- Validate serial/USB diagnostics, memory handoff and both displays without persistent writes.
- Consider a UEFI-based Linux experiment only as a separately gated, disposable test after its exact boot and recovery behavior is understood.

**Phase C — only if UEFI provides a demonstrated benefit**
- Prototype a separate, optional UEFI boot target; do not replace the default RAM-boot path.
- Require a documented recovery procedure, verified image provenance and explicit hardware validation before any persistent installation is even considered.
- Keep all destructive operations out of this port's scripts and CI.

## Safety requirements

- No `fastboot flash`, partition writes, GPT changes, boot/vendor_boot/dtbo/vbmeta writes, slot changes that persist, bootloader relocking or custom-key enrollment.
- Do not install the Project Mu UEFI release on the user's device as part of this work.
- Use RAM boot only for initial Linux bring-up and preserve stock Android and the original bootloader state.
- Never use an installer from another project as a shortcut.
- Record device state and image hashes before every test; stop if recovery behavior or exact hardware revision is uncertain.

## License and provenance

The upstream README states BSD 2-Clause for the repository. That statement is a starting point, not blanket authorization for all submodules, firmware, blobs, generated images or third-party dependencies. Keep this first pass as links and technical notes; import no upstream code or binaries until each candidate file's license and provenance are checked.

## Marathon implementation boundary

This research informs the existing Epsilon Linux port only. It does not add a QNX target. The current React Native QNX runtime and other QNX work remain separate from this Surface Duo Linux effort.
