# R1 USB diagnostics on Marathon QNX

In the isolated build, link `physical/usb-proxy.c` into the System client with `R1_USB_RESTART_ARMED`. Build `r1-usb` separately from `physical/usb-console.c`, `physical/usb-service.c` and `physical/usb-restart.c` with `R1_PHYSICAL`, `R1_USB_RESTART_ARMED` and `R1_USB_CONSOLE`. Start it in the background alongside the session. Only this process may access the USB controller. It waits for display readiness and an eight-second grace period. If the worker exits, System continues without USB. A restart grant must be refreshed within 250 ms and match the active dialog. The lab ID 1209:0001 is shared and must not ship.

On the Mac, run `python3 tools/r1-console.py` with PyUSB and libusb installed. Use `--once` for a snapshot. The default follows events and reconnects. The reader checks the device revision and protocol identity and rejects multiple candidates. It never sends an OUT transfer. Reading logs requires no power dialog. The existing remote restart protocol still requires explicit arming on the device and its separate identification exchange.

The console provides uptime, service startup, USB transitions, the fixed radio-report output and changes in the presence of /dev/wlan0_ctrl. It does not provide a command shell. The latest 32 events live in RAM. The USB host can read these diagnostics while the device is locked. Do not direct user input, network credentials or general application logs into the report.

If the host stays disconnected, check the existing USB connection status on the device. The controller requires an inherited USB clock, peripheral mode, valid VBUS and an idle endpoint. It retries without writing to a gated or busy controller. A cable alone does not prove these requirements. The host tests in `bash tests/check-console.sh` use modeled register and USB transfers. They do not qualify the physical PHY or host enumeration.

## ARM64 QNX guest regression

For a disposable VM only, build in physical/ with the QNX SDP environment loaded.

```sh
qcc -Vgcc_ntoaarch64le -Wall -Wextra -Werror -O2 -DR1_USB_MODEL -DR1_USB_CONSOLE -D_QNX_SOURCE usb-console.c usb-restart.c usb-service.c usb-gated-test.c -o service-model
qcc -Vgcc_ntoaarch64le -Wall -Wextra -Werror -O2 -D_QNX_SOURCE usb-proxy.c usb-proxy-test.c -o proxy-test
```

Include those two executables in /proc/boot in the guest only. Start
`/proc/boot/proxy-test &` from the guest launch script alongside the normal
display session, with no other USB worker. The test spawns its own worker.
The gate model aborts on any register access. Expect `USB absent PASS`,
`USB gated, stalled and exited PASS` and the normal Marathon UI. The guest
uses its own display backend and cannot test physical controller access.
