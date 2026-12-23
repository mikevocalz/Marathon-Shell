# Surface Duo (1st generation), `microsoft-epsilon`

Marathon runs on this phone from memory. Its own bootloader starts a boot image
over USB, that image takes the Marathon root over USB, and a restart brings
Android back. Nothing is installed, and Marathon keeps the phone's storage
read-only.

**State on 2026-12-23: built and tested without a phone.** No part of it has
run on a Surface Duo yet. [What is checked](#what-is-checked) lists the
evidence for each part.

## Before you start

- The bootloader must be unlocked. **Unlocking erases the phone**, and Android
  must allow it first (Developer options, OEM unlocking). These tools never
  lock or unlock it.
- Never lock the bootloader again on a modified phone, and never write its boot
  partitions. There is no public way back from a bad boot chain on this model
  ([how one was lost](../../../docs/research/SURFACE_DUO_1_PRIOR_ART.md#how-a-duo-was-lost)).
- Keep the battery above half for the first tests.

## Build

On the host [BUILDING.md](../../../docs/BUILDING.md) describes, with
`squashfs-tools`, `dtc` and `cpio` as well:

```sh
SSH_KEY=~/.ssh/id_ed25519.pub scripts/build-surface-duo-image.sh
```

This leaves `boot.img`, `root.squashfs` and `SHA256SUMS` in
`~/.cache/marathon-build/surface-duo`. A boot image accepts only the root it was
built with.

For kernel work without a root, give the kernel package's files instead. The
phone then stays in a shell in memory:

```sh
SSH_KEY=~/.ssh/id_ed25519.pub scripts/duo/build-ramboot.sh --shell KERNEL_TREE OUT_DIR
```

## Boot

1. Turn the phone off, then hold volume down and power until its bootloader
   shows. Connect it alone to the computer.
2. Run `scripts/duo/run-ramboot.sh OUT_DIR`. It checks the files, the model and
   that the bootloader is unlocked, then boots the image and sends the root.
3. The console on the screen says when Marathon starts. The cable can go then.

Until the root starts, `ssh root@172.16.42.1` works with the key given at build
time. To go back to Android, restart the phone. Hold the power button if it
does not react.

Settings, apps and files last until that restart, because they are in memory.
The root takes up to 2.6 GiB of the phone's 6 GB.

After the first boot, go back to the bootloader and compare
`fastboot getvar current-slot` with the slot the script printed. They should
match. If they do not, stop and report it.

## What each part does

| Part | Where |
| --- | --- |
| Kernel 7.3.8 with the Duo's drivers | [`linux-surface-duo`](../../../packaging/packages/linux-surface-duo/README.md) |
| Boot image, memory loader, host script | [`scripts/duo`](../../../scripts/duo) |
| Firmware, read from this phone's modem, vendor, DSP and persist partitions at every start | `duo-firmware` |
| Read-only storage | `59-duo-storage.rules`, and the loader before it |
| Audio, compute and sensor processors, then the modem for Wi-Fi | `duo-dsps.service`, `duo-modem.service` |
| Wi-Fi and Bluetooth with the phone's own addresses | `62-duo-wlan.rules`, `duo-bluetooth.service` |
| Hinge angle, and a lid switch made from it | `duo-hinge.service` |
| Posture for the shell | `duo-hinge-session.service`, [`hinge.py`](../../../docs/DUAL_SCREEN.md#linux-hinge-input) |
| Both screens, each with its touch | `duo-shell-session`, [Two screens](../../../docs/DUAL_SCREEN.md#two-screens) |
| Speaker tuning and protection, from the phone's own calibration | [`surface-duo-audio`](../../../packaging/packages/surface-duo-audio) |
| Camera sensor support | `libcamera` patch 0071, `duo_imx351.py` |

The files named without a link are in
[`device-microsoft-epsilon-marathon`](../../../packaging/packages/device-microsoft-epsilon-marathon).

The right screen is the primary one, because the camera and the earpiece are on
that half. The left one shows the launcher or a second app from 20 to 340
degrees. Closed, the lid switch turns both screens off. Folded back, only the
right one stays on.

When something only interrupts, such as Quick Settings, the second screen goes
black. It powers down after five seconds.

## What is checked

Everything here was checked on 2026-12-23. "Emulated" means QEMU on a PC. The
last column is what only a phone can show.

| Part | Checked | Still to be seen on a phone |
| --- | --- | --- |
| Kernel | Built with clang 18. Boots, emulated on arm64 | All of the phone's drivers |
| Boot image | Its header and device tree match SurfaceDuoLinux's own tool, which boots Duos. An overlay with the phone's label names applies to it | The bootloader taking it |
| Memory loader | Emulated: a wrong root is refused, the right one starts with a writable layer and its file capabilities. A write to the disk fails | USB on the phone's own port |
| USB network | Emulated controller: the network comes up and gives the computer an address | The phone's controller and cable detection |
| Host script | Tests with a stand-in `fastboot` | A real transfer |
| Firmware reader | Tests with a made-up phone | Real partitions |
| Two screens | Emulated phone with two displays: launcher on one and shell on the other, touch on each, an app moved across while it keeps drawing, and the second screen off when folded back and on again when open | Speed, both panels, touch alignment |
| Hinge | Tests with a made-up sensor processor. Emulated: its lid switch turned both screens off, and opening it lit only the lock screen | Real angles |
| Wi-Fi, Bluetooth, sound, sensors, camera, charging | Configuration only. SurfaceDuoLinux and OpenDuo1 report these working with the same drivers and files | All of it |
| Restart | Reviewed only | Kernel patch 0030 |
| Full image | The packages' install steps and the pipeline patch. No complete image has been built yet | |

`scripts/duo/qemu-ramboot.sh` repeats the loader check without a phone.

## Not in this port

- **Calls, SMS and mobile data.** The modem starts because it runs the Wi-Fi
  firmware, but Marathon's telephony is off. Linux-duo has call-audio and
  modem patches that would come next.
- **Fingerprint, GPS and suspend.** Fingerprint needs a TrustZone path nobody has
  finished. Suspend is off because other ports lost the screens after it.
- **An installer.** There will not be one while no recovery path is public.
