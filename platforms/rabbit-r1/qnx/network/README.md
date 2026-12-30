# Rabbit R1 networking on QNX

The R1 uses the MT6765 integrated SOC1 E1 radio. Marathon can stage the six stock files, load calibration through the read-only eMMC path and start a passive scan worker when a board owner supplies a live grant. The link checker only checks the static library. Running it cannot provide a radio.

## Driver boundary

On AArch64 QNX, call `r1_run_mapped_wifi` on the board owner's joinable worker. Supply a fresh `soc1_board`, a zeroed `soc1_memory`, an idle storage grant, a verified regulatory policy and a monotonic deadline in microseconds. The owner must hold exclusive access to the internal VCN33 supply, SPM, infrastructure registers, reset, BTIF clocks, interrupt routing and memory protection. Start with CONN powered off and the MCU in reset. Keep those grants and both objects alive through shutdown. Stop and join the worker, quiesce DMA and assert MCU reset. If the power state is `SOC1_POWERED`, call `soc1_power_off` before `soc1_memory_close`. A failure in `SOC1_TRANSITION` requires board recovery and retains the mappings. A failed close retains the mappings when the reset or protection check fails.

The mapped worker checks the stock firmware and calibration before enabling the PMIC rails. It follows the [MT6765 CONN power and bus sequence](https://github.com/rabbit-hmi-oss/android_kernel_rabbit_mt6765/blob/8167c8c1087f057d2ef302fc93b47554291687ec/drivers/clk/mediatek/clk-mt6765-pg.c#L846-L989). The power controller waits for both acknowledgements before de-isolation. Releasing the power-domain reset leaves the MCU reset asserted for firmware staging. The guest test uses a simulated register bank and simulated rails. For the physical register backend, embed a zeroed `soc1_io` first in the board owner and call `soc1_io_configure` before starting the worker. The owner supplies exclusive access independently of WLAN firmware ownership. The worker maps RGU, SPM and infracfg only after validating the loader tree. The [BTIF gate](https://github.com/rabbit-hmi-oss/android_kernel_rabbit_mt6765/blob/8167c8c1087f057d2ef302fc93b47554291687ec/drivers/clk/mediatek/clk-mt6765.c#L1043) uses IFR2 bit 31. PIO leaves the AP DMA clock unchanged. After draining PIO and asserting reset, release a successful vote with `soc1_btif_clock(io,0,deadline)` before powering off. An inherited clock stays enabled. A pending clock transition requires board recovery. Call `soc1_io_close` after `soc1_memory_close`. The production launcher still needs exclusive ownership, protected pool verification, interrupt exclusion, WLAN admission and DMA authorization.

Run `conn-io-test /radio.dtb` in the guest. It tests clock identity, gate acknowledgements, register permissions, remapping and MCU release with arrays. It never maps the physical controller.

The December 17 R1 boot report showed a 158842-byte tree with a 4 MiB shared region at `0xbf000000` and a 3 MiB Wi-Fi region at `0xbe000000`. Both were outside QNX system RAM. Each boot uses the live tree. The worker checks the physical extent of each uncached mapping, maps the device registers separately and checks BTIF mode. Reading the tree alone cannot establish that the radio may access the regions.

The guest-only `qnx-memory-test` checks that QNX can map and release both regions and both register banks without touching their contents. Its reset and protection callbacks are simulated. Never install the test binary in a hardware image.

The board worker verifies firmware and reads the factory Wi-Fi and Bluetooth records before changing the controller. It publishes only the bounded ROM and N9 ranges and reads back each transfer. It checks the MCU handshake, requests host control through LPCTL, programs the AXI queue quotas, starts polling DMA, checks the N9 identity twice and restricts scans to the intersection of board policy, calibration and hardware support. The Settings endpoint appears only after startup succeeds. The discovery configuration prohibits initiating transmissions. Keep it in effect until a station owner installs an approved transmit policy.

The `authorize_dma` callback confirms exclusive access with interrupts masked. It must leave DMA stopped. The worker checks for inherited queue pointers, controller errors and firmware ownership changes. DMA startup uses the [Connac configuration fields](https://github.com/rabbit-hmi-oss/android_kernel_modules_rabbit_mt6765/blob/0afdf059a0dfa17becc4bbe47363280a42224c2f/connectivity/wlan/core/gen4m/chips/common/cmm_asic_connac.c#L714-L755). The processor polls RX0 and RX1 during discovery.

The QNX Wi-Fi Driver Integration (QWDI) adapter accepts passive requests on permitted frequencies. It serializes complete beacon information elements for the supplicant using the SDK message types. Its [signal flags](https://android.googlesource.com/platform/external/wpa_supplicant_8/+/refs/heads/main/src/drivers/driver.h#361) distinguish unknown signal strength from dBm. Keep these raw records private to the worker. On QNX, `r1_run_wifi` services Settings and the supplicant on one thread. It creates a private `/dev/wlan0_ctrl` resource manager and a TAP named `wlan0` only after board startup. QWDI 2.11 uses devctl for requests and poll/read for scan events. The existence of this interface does not indicate association or internet access.

`soc1_acquire_channel` activates an infrastructure BSS and requests a time-limited firmware grant on a permitted frequency. It verifies the token, band, channel and interval before returning. Release the grant with `soc1_release_channel` on the same worker. It aborts the request, deactivates the BSS and restores passive operation. If cleanup fails the board owner must reset the radio before reuse.

## Controller link and calibration

After the ROM patch and the WMT reset, `soc1_conn_start` moves the BTIF link to full STP, sets the chip identity, finds the radio die and runs the RF calibration. This is the order Android uses on this chip ([`mtk_wcn_soc_sw_init`](https://github.com/rabbit-hmi-oss/android_kernel_modules_rabbit_mt6765/blob/0afdf059a0dfa17becc4bbe47363280a42224c2f/connectivity/common/common_main/core/wmt_ic_soc.c#L1184)). Calibration took about one second on a real R1, so allow at least 15 seconds for a board start. On failure `soc1_conn.step` names the step and `link.fault` holds any firmware assert text. Print both.

`btif_prepare` runs once on the cold BTIF block, before the first byte. It turns on the hardware handshake, clears both FIFOs and sets the thresholds. Earlier versions of this port did none of that and read the block in its reset state.

Wi-Fi calibrates N9 at start, activates BSS 0 before the first scan, and keeps the results of a scan that ended early. The older code skipped all three. No channel is allowed to transmit by any of this.

## Bluetooth

`r1_run_bluetooth` runs on its own thread once `r1_radio_ready` is true. It turns the function on, programs the factory address from `nvdata` (`APCFG/APRDEB/BT_Addr`), and serves H4 on a private Unix socket. Without a usable factory address it derives a stable, locally administered one from the Wi-Fi address. The controller's own default is the same on every R1 and is never used.

One host stack connects at a time, as the same user. The controller is reset when it leaves. A host stack that sends HCI Reset itself may need to set the address again with vendor command `0xfc1a`, least significant byte first. Whether the address survives a reset is not yet measured on R1.

This is the controller half only. Pairing, audio and HID need a host stack. Tests with Google's Bumble host over this socket covered scan, connect and GATT reads against a virtual controller. The controller never sleeps while Bluetooth is on, because the STP sleep handshake is not implemented. Measure the current draw before leaving it on.

Stop and join the Bluetooth worker before the Wi-Fi worker is torn down or the controller is reset.

`conn-link-test` and `bt-hci-test` need no vendor files and also run under CTest.

## Station packet handling

Supply a separate, zero-initialized `soc1_tx_queue` in `soc1_axi.data` before DMA setup to reserve TX0. The owner must keep it alive and unchanged through teardown. A null pointer preserves scan-only operation. Serialize access to RX0. Stop the scan worker before starting a join. Do not drain outstanding transmit completions as scan results.

The QWDI adapter checks the requested BSSID, binary SSID, frequency and WPA2-PSK/CCMP selection against a complete scan record. The station owner must program the BSS, station and channel in firmware first. Only then may it grant the channel to `soc1_join_send` and `soc1_join_poll`. A successful association enables EAPOL only. After the AP accepts the association, the serialized station owner can call `soc1_control_eapol` with the same live channel and peer. It passes addressed EAPOL frames between RX0, the nonblocking TAP and TX0. The owner must retire the TAP before changing peers. Keep IP closed until key installation and port authorization succeed. The current code does not perform that handshake. The adapter rejects unsupported security modes.

The data path uses Rabbit's [TX descriptor append](https://github.com/rabbit-hmi-oss/android_kernel_modules_rabbit_mt6765/blob/0afdf059a0dfa17becc4bbe47363280a42224c2f/connectivity/wlan/core/gen4m/chips/common/cmm_asic_connac.c#L393-L422) and [version 1 completion reports](https://github.com/rabbit-hmi-oss/android_kernel_modules_rabbit_mt6765/blob/0afdf059a0dfa17becc4bbe47363280a42224c2f/connectivity/wlan/core/gen4m/os/linux/hif/common/hal_pdma.c#L1394-L1417). A descriptor completing does not release its payload. The radio must also return the token. Translation expects single Ethernet II frames with no VLAN or aggregation. It depends on firmware for decryption and replay checks.

The worker prepares an [io-sock TAP](https://www.qnx.com/developers/docs/8.0/com.qnx.doc.neutrino.io_sock/topic/start_io-sock.html), which can pass IP packets through `soc1_tap_step` only after authorization. Close it on link loss. A board service must still supply exclusive hardware access, the firmware station configuration, association events and key installation. The installed image does not start these paths. Do not start DHCP on a simulated station.

The implementation follows Rabbit's [MT6765 platform setup](https://github.com/rabbit-hmi-oss/android_kernel_modules_rabbit_mt6765/blob/0afdf059a0dfa17becc4bbe47363280a42224c2f/connectivity/common/common_main/platform/mt6765.c#L868-L930), [AXI bus mapping](https://github.com/rabbit-hmi-oss/android_kernel_modules_rabbit_mt6765/blob/0afdf059a0dfa17becc4bbe47363280a42224c2f/connectivity/wlan/core/gen4m/chips/connac/connac.c#L219-L261) and [queue scheduler](https://github.com/rabbit-hmi-oss/android_kernel_modules_rabbit_mt6765/blob/0afdf059a0dfa17becc4bbe47363280a42224c2f/connectivity/wlan/core/gen4m/chips/common/cmm_asic_connac.c#L486-L614).

## Build a private network payload

Start in the QNX platform directory. Stage the stripped AArch64 QNX files named in `pack-ifs.py` in an SDK directory. Keep the firmware and output outside the repository. Pass a new output directory and the absolute path where mkifs will see that directory.

```sh
umask 077
python3 network/pack-ifs.py "$SDK_STAGE" "$PRIVATE_FW" "$OUT" "$MKIFS_OUT"
qcc -Vgcc_ntoaarch64le -D_QNX_SOURCE -O2 -I"$OUT" network/expand-net.c -lzstd -lz -o "$OUT/expand-net"
```

Use the generated `network.build` with the links, mount point, waitfor utility, lease hook and configuration in `dhcp.build`. Omit duplicate raw binaries from the latter. Include the runtime dependencies for io-sock and the expander, including libfdt, zstd and zlib. Run `expand-net` synchronously before starting io-sock. Abort network startup if expansion fails. A partial expansion rolls back only the objects created by that invocation.

The board owner runs `/proc/boot/ksh /etc/start-dhcp.sh wlan0` after association. The DHCP process uses a private [QNX RAM disk](https://www.qnx.com/developers/docs/8.0/com.qnx.doc.neutrino.utilities/topic/d/devb-ram.html) for file locks. It refuses an existing RAM disk on initial startup. The resolver hook accepts up to three usable IPv4 servers, replaces the resolver file atomically and drops stale servers on lease loss. For a guest, compile the hook with `R1_LEASE_VM` and include the virtual Ethernet driver. Keep that option out of the R1 image.

## Reproduce the checks

```sh
bash tests/make-wifi-fixtures.sh "$NEW_FIXTURES"
bash tests/check-board.sh "$CHECK" "$R1_DTB" "$PRIVATE_FW/aw87xxx_acf.bin"
bash tests/check-radio.sh "$CHECK" "$PRIVATE_FW" "$CHECK/placed.dtb" "$NEW_FIXTURES"
bash tests/check-camera.sh "$CHECK" "$R1_DTB"
```

Generate fixtures on a host with mke2fs, truncate and Python 3. The native host tests use libfdt, OpenSSL, zlib and the address and undefined behavior sanitizers. Set FDT_PREFIX and OPENSSL_PREFIX for nonstandard installations. Use only synthetic images as fixtures.

For QNX guest client tests, configure CMake with `-DR1_GUEST_TESTS=ON`. Build `network-client-test` and `camera-client-test` and run them after Qt expansion with a writable temporary directory. Both use separate test endpoints. The camera test uses a generated RAW10 frame and a temporary MMKV gallery. Never ship the fixture or test programs in the hardware image. A guest Ethernet lease, DNS lookup and trusted HTTPS fetch test the IP stack independently of the physical radio.


For the native radio tests set `R1_AMP_PROFILE` to the verified factory profile when building the existing full board archive. Build the CMake targets `discovery-test`, `board-radio-test` and `qwdi-scan-test`. Run the first two in `/firmware` with the stock set staged there. Pass the placed DTB and synthetic 64-bit ext4 fixture as arguments to `board-radio-test`. Run `qwdi-scan-test`, `data-test` and `join-test` with no arguments. In a disposable guest with io-sock and ifconfig, run `tap-test` after /dev/tap appears. It sends an ARP request from a simulated RX descriptor and checks the response from the guest network stack in TX0. It uses the documentation subnet 192.0.2.0/24. The tests use register fixtures and the real QNX message definitions. They never request ownership of the physical radio. Allow at least 16 MiB of disposable test storage when running the separate MMKV Gallery test alongside DHCP.

## Supplicant regression on an isolated ARM64 QNX guest

Build with `R1_GUEST_TESTS=ON` and include `qwdi-control-test` in the test IFS only. Start io-sock with TAP support and slogger2, then run the test worker in the background. Wait for `/dev/wlan0_ctrl` and run `wpa_supplicant-2.11 -dd -Dqwdi -iwlan0 -c/proc/boot/wpa.conf` using this guest-only configuration. The test name deliberately matches none of the simulated beacons.

```ini
ap_scan=1
passive_scan=1
network={
    ssid="QNX-TEST-ONLY"
    key_mgmt=NONE
}
```

Capture the worker output and `slog2info` after four seconds in the same log. Run `sh tests/check-qwdi-guest.sh <log-path>` on the host. The test covers devctl, event delivery, the supplicant BSS cache and delivery of one synthetic EAP Request/Identity from the selected peer. A second simulated sender must be filtered out. The guest supplicant can log a packet filter warning and defer the received frame while unassociated. Reception alone does not prove authentication. It does not exercise hardware, association, the external control socket or DHCP.

## Read-only EMI startup check

The external R1 BSP hook is in `physical/startup/emi-bsp.patch`. Apply it to the BSP source copy before linking startup. Include `physical/startup` in the header path and link `physical/startup/radio-emi.c` and `src/devices/qnx/radio/resources.c` with the same startup flags. Define `R1_EMI_STARTUP` only for the physical R1 startup objects. Leave it undefined in user processes and VM builds. Rebuild the entry wrapper for the resulting ELF entry address.

The check follows the [MT6765 region read protocol](https://github.com/rabbit-hmi-oss/android_kernel_rabbit_mt6765/blob/8167c8c1087f057d2ef302fc93b47554291687ec/drivers/misc/mediatek/emi/submodule/mpu_v1.c#L72-L80). It does not set, clear or lock regions. Startup publishes the two observations in a private typed string. The read-only report prints them after the RAM check. The VM prints `EMI monitor skipped`. A missing entry provides no evidence of access.

A match requires an exact locked carveout with AP and CONN access only. This conservative comparison excludes the general region 31 AP fallback. It cannot establish active ownership, interrupt exclusion, DMA safety or the correct policy for a different firmware version. Never use a historical startup result in place of a live protection grant.
