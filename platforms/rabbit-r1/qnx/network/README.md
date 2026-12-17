# Rabbit R1 networking on QNX

The R1 uses the MT6765 integrated SOC1 E1 radio. Marathon can stage the six stock files, load calibration through the read-only eMMC path and start a passive scan worker when a board owner supplies a live grant. The link checker only checks the static library. Running it cannot provide a radio.

## Driver boundary

Call `r1_run_wifi` on a joinable worker with the active loader tree, a fresh `soc1_board`, an idle storage grant, a verified regulatory policy and a monotonic deadline in microseconds. The owner must hold the power rails, clocks, reset, BTIF, Wi-Fi aperture, interrupt routing and both protected memory pools. The shared pool is 4 MiB and the DMA pool is 3 MiB. Keep the owner alive through shutdown. After an uncertain failure, quiesce the hardware before releasing any mappings or attempting another start.

The board worker verifies firmware and reads the factory Wi-Fi record before changing the controller. It publishes only the bounded ROM and N9 ranges and reads back each transfer. It checks the MCU handshake, requests host control through LPCTL, programs the AXI queue quotas, starts polling DMA, checks the N9 identity twice and restricts scans to the intersection of board policy, calibration and hardware support. The Settings endpoint appears only after startup succeeds. The commands prohibit initiating transmissions.

The `authorize_dma` callback confirms exclusive access with interrupts masked. It must leave DMA stopped. The worker checks for inherited queue pointers, controller errors and firmware ownership changes. DMA startup uses the [Connac configuration fields](https://github.com/rabbit-hmi-oss/android_kernel_modules_rabbit_mt6765/blob/0afdf059a0dfa17becc4bbe47363280a42224c2f/connectivity/wlan/core/gen4m/chips/common/cmm_asic_connac.c#L714-L755). The processor polls RX0 and RX1 during discovery.

The QNX Wi-Fi Driver Integration (QWDI) adapter accepts passive requests on permitted frequencies. It serializes complete beacon information elements for the supplicant using the SDK message types. Its [signal flags](https://android.googlesource.com/platform/external/wpa_supplicant_8/+/refs/heads/main/src/drivers/driver.h#361) distinguish unknown signal strength from dBm. Keep these raw records private to the worker. The adapter and Settings must use the same serialized worker. An io-sock driver still has to dispatch requests to it.

The device still needs the MT6765 board owner, management and data traffic, an io-sock WLAN driver, and association and authentication through the supplicant. A passive scan or a loaded supplicant alone cannot establish a connection. Launch DHCP only after the driver has produced an associated interface.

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


For the native radio tests set `R1_AMP_PROFILE` to the verified factory profile when building the existing full board archive. Build the CMake targets `discovery-test`, `board-radio-test` and `qwdi-scan-test`. Run the first two in `/firmware` with the stock set staged there. Pass the placed DTB and synthetic 64-bit ext4 fixture as arguments to `board-radio-test`. Run `qwdi-scan-test` with no arguments. The tests use register fixtures and the real QNX message definitions. They never request ownership of the physical radio. Allow at least 16 MiB of disposable test storage when running the separate MMKV Gallery test alongside DHCP.
