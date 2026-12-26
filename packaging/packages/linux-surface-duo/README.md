# linux-surface-duo

Linux 7.3.8 for the first Surface Duo. The patches and base config come from
[SurfaceDuoLinux](https://github.com/atzandrew/SurfaceDuoLinux/tree/09587efdd13b7c6bba6903d7752e3d3b3040e121/kernel)
at `09587efdd13b7c6bba6903d7752e3d3b3040e121`, unchanged. Its author reports booting this set on a Duo with GCC.
Marathon builds it with clang and `marathon.config`. Built on 2026-12-23 with
clang 18 on x86_64: the image needs 50 MiB in memory, under the bootloader's
limit of about 60 MiB. It boots in QEMU's `virt` machine with the RAM-boot image
(`scripts/duo`). It has not been booted on a phone.

| File | Role |
| --- | --- |
| `config-surface-duo.aarch64` | SurfaceDuoLinux's `kernel/duo1-738.config` |
| `marathon.config` | What Marathon needs on top; the build fails if an option is dropped |

## Patches

The kernel and these patches are GPL-2.0-only. "Signed" shows whether the patch
carries a `Signed-off-by`. The unsigned ones need their author's sign-off before
anyone submits them upstream.

| No. | Patch | Author | Origin | Signed |
| --- | --- | --- | --- | --- |
| 0001 | drm/panel: add Microsoft Surface Duo panels | Bryson | Linux Duo Bench 0044 | yes |
| 0002 | drm/msm/dsi: apply the source PLL parents again at power-on | Bryson | Linux Duo Bench 0059 | yes |
| 0003 | drm/msm/dsi: let a panel turn off command-mode MDP burst | Bryson | Linux Duo Bench 0036 | yes |
| 0004 | arm64: dts: qcom: sm8150-microsoft-surface-duo: carry linuxduobench v6.19 board description | atzero | Linux Duo Bench v6.19 series final state (uart13 is upstream) | no |
| 0006 | regulator: qcom-rpmh: don't read back RPMh state by default | atzero | SurfaceDuoLinux | no |
| 0007 | power: supply: qcom_smbx: carry linuxduobench v6.19 driver (SMB5/pm8150b) | atzero | Linux Duo Bench 0025-0034 and its driver | no |
| 0008 | drm/msm/dsi: hold the PHY PLL up while re-applying the source parents | atzero | SurfaceDuoLinux | no |
| 0009 | Input: add Surface Duo touchscreen driver | atzero | SurfaceDuoLinux | no |
| 0010 | Input: surface-duo-touch - steady the reported position | atzero | SurfaceDuoLinux | no |
| 0011 | drm/msm: align kernel-managed GPU iovas of 64 KiB+ objects to 64 KiB | Bryson | Linux Duo Bench 0090 | yes |
| 0012 | drm/msm: align small GPU buffers to 64 KiB too | atzero | SurfaceDuoLinux | no |
| 0013 | Input: surface-duo-touch - keep taps at the edge off the last pixel | atzero | SurfaceDuoLinux | no |
| 0014 | media: qcom: camss: add SM8150 | Bryson | Linux Duo Bench (v6.19 tree) | yes |
| 0015 | media: i2c: add Sony IMX351 driver | atzero | SurfaceDuoLinux | no |
| 0016 | power: supply: add SMB1381 driver | atzero | SurfaceDuoLinux | no |
| 0017 | arm64: dts: qcom: sm8150-microsoft-surface-duo: complete the I2C devices | atzero | SurfaceDuoLinux | no |
| 0018 | ASoC: codecs: wcd934x: no headset detection on boards without a jack | Bryson | Linux Duo Bench 0051 | yes |
| 0019 | ASoC: qcom: q6asm-dai: leave a failed prepare retryable | Bryson | Linux Duo Bench 0053 | yes |
| 0020 | ASoC: qcom: qdsp6: q6core: register custom topologies with the DSP | Bryson | Linux Duo Bench 0068 | yes |
| 0021 | ASoC: qcom: qdsp6: q6routing: use a backend's own copp topology and calibration | Bryson | Linux Duo Bench 0069 | yes |
| 0022 | ASoC: qcom: qdsp6: q6afe: use a port's own topology and calibration | Bryson | Linux Duo Bench 0070 | yes |
| 0023 | ASoC: qcom: sdm845: allow a link's backend format to be set in the DT | Bryson | Linux Duo Bench 0071 | yes |
| 0024 | ASoC: qcom: q6asm-dai: only offer 16 bit samples | atzero | SurfaceDuoLinux | no |
| 0025 | ASoC: codecs: wsa881x: unmute when the stream starts | atzero | SurfaceDuoLinux | no |
| 0026 | power: supply: qcom_smbx: use the SMB5 register scales on PM8150B | atzero | SurfaceDuoLinux | no |
| 0027 | power: supply: bq27xxx: report the BQ27742 cell protector in health | atzero | SurfaceDuoLinux | no |
| 0028 | power: supply: add the Surface Duo battery pack manager | atzero | SurfaceDuoLinux | no |
| 0029 | misc: fastrpc: Allocate message buffer from remote heap for sensors PD | Robin Snyders | upstream submission (Robin Snyders) | yes |
| 0030 | power: reset: msm: restart the Surface Duo through PS_HOLD | Marathon | this package | no |

## Before charging a phone

Keep `0007` and `0026` together. SurfaceDuoLinux measured 4.69 V and 3.9 A with
`0007` alone, because the driver used another chip's register scales. Watch both
battery temperatures on the first test.

## Updating

Check that the series applies to the new 7.3.y release, change `pkgver` and the
tarball checksum, then boot it from RAM. The set also applies to 7.3.11.
