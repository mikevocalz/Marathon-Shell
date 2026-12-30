# LTE on R1

The R1 has an LTE modem (MD1, `MOLY.LR12A.R3.MP.V230`) inside the MT6765. The bootloader loads its firmware from the active slot's `md1img`. The phone side must power it, complete two handshakes, answer its file and RPC requests, and carry AT and IP traffic.

This directory has the two parts that touch no hardware. **It cannot start the modem yet.**

| Layer | State |
|---|---|
| Data session over AT: SIM, registration, APN, addresses, DNS, MTU, loss and back-off | `lte-session.c` and `at-fields.c`, host tested |
| File service and RPC message framing | `ccci-stream.c`, host tested |
| File service operations on a private copy of the modem's NVRAM | To port from Marathon's own `packaging/packages/q25-modem/userspace/fsd/ccci_fsd.c` (Apache-2.0) |
| Modem power, clocks and release | To do, needs the device |
| Shared memory, CCIF mailbox and CLDMA queues | To do, needs the device |
| Handshakes and runtime data | To do, needs the device |
| `ccmni` to the io-sock TAP | To do |
| Calls and texts | After data. Stock R1 service is data only |

## Order of work

1. **Read only.** Parse `/chosen` `ccci,modem_info_v2` and the MD1 reserved memory from the live tree. Report the image type and the region. Write nothing.
2. **NVRAM copies.** Read `nvdata`, `nvcfg`, `protect1` and `protect2` into private storage. The modem writes its NVRAM while it runs. Serve it copies only, never the partitions. They hold this unit's radio calibration and identity, and nothing can regenerate them.
3. **Power.** Follow `md_cd_power_on` and `md_cd_let_md_go`: clock gate, `vmodem` at 0.8 V, the MD1 power domain, `SRCCLKENA`, PLLs, modem watchdog off. Prove power off before power on is allowed to continue.
4. **Handshakes.** CLDMA control queue, runtime data, the CCB descriptor table, then state ready. An empty CCB table makes the modem assert.
5. **AT.** `ttyC0` to `lte-session.c`. Expect `+EIND: 128` about 1.5 s after ready and the SIM about 5 s after start.
6. **Data.** One `ccmni` queue to a TAP, addresses and DNS from `lte_link`.

Keep mobile data off by default. A locked SIM stops the session, and no PIN is ever sent from here. Do not change the IMEI, bands or carrier restrictions. Do not present the R1 as able to make emergency calls.

## Sources

- [r1metal's modem notes](https://github.com/nesdeq/r1metal-rabbit-r1-source/blob/7c034c7/docs/hardware/modem.md), measured on a real R1 with LTE data working. GPL-2.0.
- [haretic's MT6765 modem driver](https://github.com/haretic/android-kernel-mt6765-rabbitr1/tree/e42080cd962bd07dab4475663e35740c281505d6/drivers/staging/mtk-ccci) and [its Android setup](https://github.com/haretic/android_device_rabbit_r1/tree/7e62f50/modem). The driver is GPL-2.0.
- Marathon's Q25 modem userspace, already in this repository under `packaging/packages/q25-modem/userspace`. `ccci_fsd.c`, `ccci_mdinit.c` and `ccci_rpcd.c` are Apache-2.0 and give the file service, start order and RPC answers. `common/ccci_ioctl.h`, `common/ccci_rpc.h` and `ccci_rpc_route.c` are GPL-2.0, so do not copy those here.
- Marathon's `modemmanager-mtk-ccci` patches for Zinwa Q25 and P26, for later calls and texts. Those phones use DPMAIF. R1 uses CLDMA, so the transport does not carry over.

The files here were written from the documented message formats. No GPL source was copied into this Apache-2.0 tree.
