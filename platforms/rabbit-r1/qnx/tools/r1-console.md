# R1 USB diagnostics on Marathon QNX

This private lab build shares the existing MediaTek USB endpoint zero with the System input loop. Compile the physical System session with `R1_USB_CONSOLE` and `R1_USB_RESTART_ARMED`, linking `physical/usb-console.c` and `physical/usb-restart.c` once. No second USB controller owner may run. The lab ID 1209:0001 is shared and must not ship.

On the Mac, run `python3 tools/r1-console.py` with PyUSB and libusb installed. Use `--once` for a snapshot. The default follows events and reconnects. The reader checks the device revision and protocol identity and rejects multiple candidates. It never sends an OUT transfer. Reading logs requires no power dialog. The existing remote restart protocol still requires explicit arming on the device and its separate identification exchange.

The console provides uptime, System loop activity, USB transitions, the fixed radio-report output and changes in the presence of /dev/wlan0_ctrl. It does not provide a command shell. The latest 32 events live in RAM. The USB host can read these diagnostics while the device is locked. Do not direct user input, network credentials or general application logs into the report.

If the host stays disconnected, check the existing USB connection status on the device. The controller requires an inherited USB clock, peripheral mode, valid VBUS and an idle endpoint. It retries without writing to a gated or busy controller. A cable alone does not prove these requirements. The host tests in `bash tests/check-console.sh` use modeled register and USB transfers. They do not qualify the physical PHY or host enumeration.
