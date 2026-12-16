# Marathon Developer Bridge

Use a Mac or Linux workstation with Python 3.10+ and OpenSSH. Run the commands from the repository root. The bridge talks to a running Marathon session over SSH. It cannot enable SSH, change the bootloader, or make a stock Rabbit OS unit run Marathon.

## Connect

1. Enable **Remote connection** on your development device. Use its USB network or a private network.
2. Obtain the SSH host key fingerprint directly from the device or a trusted administrator. Compare it during the first connection with OpenSSH. Stop on a mismatch. The bridge requires an existing matching key in your known hosts.
3. Replace `user@marathon.local` below with the desktop account and address from the device. Use an unbracketed IPv6 address such as `user@fe80::1%en0` if needed.

```sh
python3 tools/mdb/mdb.py user@marathon.local status
python3 tools/mdb/mdb.py -p 22 -i ~/.ssh/marathon user@marathon.local diagnostics
```

The bridge ignores SSH configuration files. It passes no passwords on the command line and disables agent and X11 forwarding. OpenSSH handles authentication. Local keys and the local agent still work. No commands use sudo. The Linux commands check for the Marathon shell executable and refuse a root session. The status report lists tools present on the target. Access to the graphical session bus and journal can still vary by image.

## Work with an app

```sh
python3 tools/mdb/mdb.py user@marathon.local install ./demo.marathon
python3 tools/mdb/mdb.py user@marathon.local launch notes
python3 tools/mdb/mdb.py user@marathon.local logs --lines 40 --match notes
```

- **Install** requires the developer image's `marathon-dev`, `mktemp`, `base64`, and an adjacent `demo.marathon.minisig`. The bridge streams the package to a private temporary directory and asks the target to verify its signature before installing. Only install trusted builds. Updates requesting extra permissions stop for review. There is no unsigned mode or automatic permission approval. If interrupted during installation, check device state before trying again.
- **Launch** asks the active session's Navigation1 service to launch an installed ID through `busctl`. Success means the shell accepted the request. The first frame and runtime still need verification.
- **Logs** follows the `marathon-shell` journal tag. Use `--once` for a snapshot or Ctrl+C to end the stream. Filtering is local and case-insensitive. Treat output as private. No transcript is saved by the bridge.

## Attach Metro

Start Metro on your computer at loopback port 8081. Use a trusted development device whose SSH server permits remote forwarding and binds reverse forwards to loopback. Do not use a server that forces wildcard bindings with GatewayPorts.

```sh
python3 tools/mdb/mdb.py user@marathon.local metro
```

Keep the tunnel running. Open a compatible React Native development build configured for `127.0.0.1:8081` on the device. In another terminal run the following local check.

```sh
python3 tools/mdb/mdb.py user@marathon.local metro --inspect
```

The inspector count covers all clients reported by local Metro. Select the correct app in React Native DevTools from the Metro terminal. Refresh and inspector support depend on that app's runtime. The bridge does not bundle a runtime, start Metro, or turn a production app into a debug build. Stop the tunnel with Ctrl+C and disable remote access when finished.

## Check platform prerequisites

```sh
python3 tools/mdb/mdb.py user@marathon.local recovery
python3 tools/mdb/mdb.py user@qnx-board.local momentics --ide /path/to/qde
```

Recovery inspects available fallback metadata. It does not switch slots or reboot. Momentics checks host tools and an existing QNX target. It never starts a debug service. Use the actual QNX board address separately from your Marathon Linux device.

## Test without hardware

```sh
python3 -m unittest discover -s tools/mdb
```

The suite simulates OpenSSH and the target commands. Device credentials, a physical R1, and a running Metro server are unnecessary.

The diagnostics command counts visible V4L2 nodes and checks the Linux platform driver for a bound MS35774 motor. Neither proves image capture or movement. Use the Camera app to check the preview. The bridge never drives the motor.
