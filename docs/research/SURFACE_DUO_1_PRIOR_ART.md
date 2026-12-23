# Surface Duo 1 prior art, 2026-12-23

What other people have already made work on the first Surface Duo (`epsilon`,
SM8150), what Marathon already has, and what is left to write. The port plan
is [SURFACE_DUO_1_PORT.md](../SURFACE_DUO_1_PORT.md).

Repositories were cloned and read at the revisions below unless a row says
otherwise. "Works" is the source project's claim on its own phone. Nothing here
has run on a Duo under Marathon.

## Findings that change the plan

1. **The kernel port to 7.3 exists.** Two projects carry the Duo patches on
   Linux 7.3, which kernel.org lists as [longterm until October 2028](https://www.kernel.org/category/releases.html).
   Do not forward-port the 6.19 series again.
2. **Touch no longer needs iptsd.** SurfaceDuoLinux has an in-kernel multitouch
   driver that registers one input device per screen, in panel pixels.
3. **The hinge is solved outside IIO.** The angle comes from the sensor DSP
   through libssc. `scripts/device/hinge.py` reads IIO and will not find it.
   `fold-layout.sh stream` can take the values unchanged.
4. **RAM boot needs slot A selected first.** Three projects report that
   `fastboot boot` is refused until `fastboot --set-active=a` runs in the same
   session. They report the selection is lost at the next reboot.
5. **QNX has run on this silicon family.** QNX's SDP 7.1 Screen update lists the
   SA8155P with Adreno 640. That is a supplier board package, not a Duo BSP.

## Patch sets checked against real kernel trees

Each series was applied in order with `git apply --cached` to the tagged tree
from [gregkh/linux](https://github.com/gregkh/linux). This proves they apply. It
does not prove they build or boot.

| Series | Base | Result | Use |
| --- | --- | --- | --- |
| [SurfaceDuoLinux `patches-7.3.8`](https://github.com/atzandrew/SurfaceDuoLinux/tree/09587efdd13b7c6bba6903d7752e3d3b3040e121/kernel/patches-7.3.8) | v7.3.8 | 29 of 29 apply | **Base.** Smallest set; panels, touch, charging, camera, audio, sensors |
| [Linux-duo `series`](https://github.com/Macieqowski/Linux-duo/tree/33ed6abc234cf3b925a4198f434a2c53bd3b05e7/tools/linux/kernel/series) | v7.3.5 | 85 of 85 apply | Take call audio (`0056`–`0072`, `0080`–`0085`), IPA modem data and speaker fixes |
| [Linux Duo Bench `series`](https://github.com/brysonwf/linuxduobench/tree/f56c4018f11d3863819ef68892126dec80f9144c/tools/linux/kernel/series) | v6.19 | 90 of 90 apply | Origin of most patches; fallback and driver notes |
| [linux-sm8150-epsilon `series-local`](https://github.com/zer0yu/linux-sm8150-epsilon/tree/9e54d72d856d2d1c9a15a7683786bd5f75c8e778/kernel/series-local) | 92-patch set on v6.19 | not tested; its base is another branch | Read for display, GMU and UFS stability fixes |

SurfaceDuoLinux also has a [patch-by-patch audit](https://github.com/atzandrew/SurfaceDuoLinux/blob/09587efdd13b7c6bba6903d7752e3d3b3040e121/docs/patch-audit.md)
of what 7.3 already contains. Its author marks the upstream calls as unverified.
The panel and touch drivers are absent from v7.3.8, so those must be carried.

## Reuse by subsystem

| Subsystem | Take from | State there | Marathon work left |
| --- | --- | --- | --- |
| Boot image | Linux Duo Bench [`make-abl-image.sh`](https://github.com/brysonwf/linuxduobench/blob/f56c4018f11d3863819ef68892126dec80f9144c/tools/linux/abl/make-abl-image.sh) | Works; handles `/memory`, the vendor overlay and ABL size limits | Wrap as an image target |
| Two panels | SurfaceDuoLinux `0001`–`0004`, `0008` | Works at 60 Hz in the source series | Two outputs in the compositor |
| Touch | SurfaceDuoLinux `0009`, `0010`, `0013` | Multitouch on both screens | Map each input device to its output |
| GPU | Mesa freedreno and Turnip, plus `0011`, `0012` | Works; the patches fix 64 KiB alignment faults | Measure Marathon's scene |
| Hinge, posture, light, proximity | [libssc](https://codeberg.org/DylanVanAssche/libssc), [hexagonrpc](https://github.com/linux-msm/hexagonrpc), `0029`, SurfaceDuoLinux [`docs/sensors.md`](https://github.com/atzandrew/SurfaceDuoLinux/blob/09587efdd13b7c6bba6903d7752e3d3b3040e121/docs/sensors.md) | Works until suspend, then the sensor DSP crashes | Small bridge to `fold-layout.sh stream` |
| Audio | SurfaceDuoLinux `0018`–`0025`, OpenDuo1 [UCM files](https://github.com/zer0yu/openduo1/tree/820eb119f6c102d8c85886d791c7e063954e932b/devices/surface-duo1/overlay/usr/share/alsa/ucm2) | Speaker and microphones work | Package UCM; tuning comes from the user's phone |
| Wi-Fi, Bluetooth | Mainline ath10k and hci_qca | Works | Firmware import from the user's phone |
| Modem, calls, SMS, GPS | Linux-duo | Data; 2G calls and SMS with an EFS workaround on a copy; GPS fix in about 6 minutes | Marathon telephony integration |
| Charging | SurfaceDuoLinux `0007`, `0016`, `0026`–`0028` | Works | Temperature guard before any test |
| Camera | SurfaceDuoLinux `0014`, `0015` and its [libcamera patches](https://github.com/atzandrew/SurfaceDuoLinux/tree/09587efdd13b7c6bba6903d7752e3d3b3040e121/packages/libcamera) | Partial | libcamera package and tuning |
| Suspend | Linux Duo Bench notes | Conflicting: works there, broken in OpenDuo1, off in Linux-duo | Leave off |
| Fingerprint | Droidian reports it works on Android 11 vendor drivers | Experimental on mainline | Leave off |

## Projects

| Project | Read at | License | Role |
| --- | --- | --- | --- |
| [SurfaceDuoLinux](https://github.com/atzandrew/SurfaceDuoLinux) | `09587efd`, 2026-12-21 | MIT; kernel GPL-2.0 | Arch on 7.3.8. Newest and closest to our needs |
| [Linux-duo](https://github.com/Macieqowski/Linux-duo) | `33ed6abc`, 2026-11-20 | GPL-2.0 | Debian on 7.3.5. The README banner says untested, but later sections record phone tests |
| [Linux Duo Bench](https://github.com/brysonwf/linuxduobench) | `f56c4018`, 2026-11-09 | GPL-2.0-or-later | Origin of the drivers. Unmaintained since its phone was bricked |
| [sam1am release](https://github.com/sam1am/linuxduobench/releases/tag/duo-debian-2026.11.12) | release page | GPL-2.0-or-later | Same series installed on a second Duo |
| [OpenDuo1](https://github.com/zer0yu/openduo1), [kernel](https://github.com/zer0yu/linux-sm8150-epsilon), [UI](https://github.com/zer0yu/openduo1-ui), [boot](https://github.com/zer0yu/openduo1-boot) | 2026-11-30 | MIT; GPL-2.0; GPL-3.0; MIT | Device overlay, [hardware matrix](https://github.com/zer0yu/openduo1/blob/820eb119f6c102d8c85886d791c7e063954e932b/HARDWARE.md), dual-screen behaviour |
| [Matrix](https://github.com/Matrix-Hardline/matrix-duo) | `4481fd6e`, 2026-11-07 | GPL-3.0 | Vendor 4.14 kernel; libssc hinge and posture classes. Its installer repartitions |
| [postmarketOS-style port](https://github.com/collaboratetech/PostMarketOS-Surface-DUO) | `206ebb77`, 2026-11-14 | GPL-3.0 | Vendor 4.14; Phosh on both screens. `kygol304` is the same commit |
| [Droidian](https://github.com/agentsco-lab/surfaceduo-droidian) | page only; clone refused | Mixed | Android 11 vendor drivers. Broadest feature list, different architecture |
| [Hingeboard](https://github.com/brysonwf/hingeboard) | `00f1aa94`, 2026-12-22 | GPL-2.0 | Keyboard-on-one-panel behaviour |
| [Mu UEFI for Duo](https://github.com/WOA-Project/mu_andromeda_platforms) | search listing | BSD-2-Clause | UEFI. [MU-sm8150pkg](https://github.com/map220v/MU-sm8150pkg) is derived from its predecessor |
| [UniXNU-epsilon](https://github.com/SE-Terry/UniXNU-epsilon) | `1697218b`, 2026-11-17 | none stated | Measured memory map, interrupt and timer facts for non-Linux kernels |
| [U-Boot](https://github.com/u-boot/u-boot) | `904d52b`, 2026-12-21 | GPL-2.0 | Has SM8150 clock and pinctrl drivers and the Duo device tree. No one here has shown it booting a Duo |

Marathon is Apache-2.0. Ship GPL work as separate packages or processes with
its notices. Do not copy GPL compositor or shell code into `shell/`. UniXNU
states no license, so use its measurements and not its code.

## Device facts to keep

| Fact | Value | Source |
| --- | --- | --- |
| Touch controller | One SPI chip scans both screens, `045E:0C01` | Linux Duo Bench, SurfaceDuoLinux |
| Hinge mask | 84 px; right panel starts at x = 1434, canvas 2784 × 1800 | OpenDuo1 |
| Hinge angle | 0 closed, 180 flat, 360 folded back | SurfaceDuoLinux |
| Boot image | Header v2, kernel under about 60 MiB, ramdisk well under 40 MB | Linux Duo Bench |
| Restart | `reboot` hangs; projects write 0 to `0x0c264000` | Linux Duo Bench, OpenDuo1, Linux-duo |
| Panel maker | Disputed: Samsung or LG | SurfaceDuoLinux, UniXNU |

## How a Duo was lost

Linux Duo Bench wrote `boot_a` and a self-signed `vbmeta_a`, changed slot flags,
enrolled its own key and locked the bootloader. After unlocking again, no image
booted on either slot, including Microsoft's. See its
[brick record](https://github.com/brysonwf/linuxduobench/blob/f56c4018f11d3863819ef68892126dec80f9144c/docs/brick-record.md).
A separate [owner report](https://github.com/Jem-isme/surface-duo1-brick-report)
found every public EDL loader rejected.

SurfaceDuoLinux now starts from `boot_a` by itself. That is evidence it can be
done, not a reason to do it here.

## Already in this repository

| Existing work | Reuse |
| --- | --- |
| [PR #23](https://github.com/mikevocalz/Marathon-Shell/pull/23), `docs/DUAL_SCREEN.md` | Fold contract, simulator, companion pane |
| `scripts/device/fold-layout.sh stream` | Accepts posture samples from any source |
| `devices/oneplus/enchilada`, `socs/sdm845.toml` | Qualcomm phone layout. Dormant, and its GPU was never brought up |
| `packaging/packages/linux-marathon` | Kernel package pattern. It pins an SDM845 6.14-rc5 tree, so the Duo needs its own package |
| `scripts/flash/flash-minimal-mp01.sh` | Slot selection handling only. Do not reuse its writes |
| Branch [`local/marathon-qnx`](https://github.com/mikevocalz/Marathon-Shell/tree/local/marathon-qnx/platforms/rabbit-r1/qnx) | QNX startup, framebuffer handoff, USB console and storage patterns. The drivers are MediaTek-specific |

## QNX

- QNX's [SDP 7.1 Screen update](https://www.qnx.com/developers/articles/rel_6934_0.html)
  lists "Qualcomm Hanna (QC8155)", an SA8155P with Adreno 640. Linux's
  `sa8155p.dtsi` includes `sm8150.dtsi`, so the two share a SoC description.
- The [public BSP page](https://qnx.software/en/developers/get-started/board-support-packages)
  has no Qualcomm board. Ask QNX or Qualcomm whether the SA8155P package can be
  licensed, and whether an SDP 8.0 version exists.
- [UniXNU-epsilon](https://github.com/SE-Terry/UniXNU-epsilon/blob/1697218b076d4c00d106d7f19caee82c4f265f2e/README.md)
  measured what a startup program needs: DRAM banks, GICv3 at `0x17A00000` and
  `0x17A60000`, virtual timer INTID 19 and a 19.2 MHz counter. It reports a UEFI
  framebuffer at `0x80600000` for the left panel only.
- It also found the Duo UEFI drops the bootloader's device-tree pointer.

## What is left to write

1. A `linux-surface-duo` package from the 7.3 series and Marathon's config.
2. A RAM-boot image target.
3. A libssc process that prints posture lines for `fold-layout.sh stream`.
4. Two-output support in the compositor. It uses one `QWaylandOutput` and
   `primaryScreen()` throughout. None of the projects above supplies this.
5. Firmware import from the user's own phone, read-only.
6. Panel-aware lock, keyboard, dialogs and task switching.
