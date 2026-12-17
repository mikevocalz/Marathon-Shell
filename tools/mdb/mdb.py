#!/usr/bin/env python3
"""Marathon Developer Bridge for an explicitly trusted SSH target."""
import argparse
import base64
import http.client
import ipaddress
import json
import os
from pathlib import Path
import re
import shlex
import subprocess
import sys


def target(value):
    # No SSH flags, paths, inline ports, URLs or unauthenticated local defaults.
    user, _, host = value.partition("@")
    if not re.fullmatch(r"[a-z_][a-z0-9_-]{0,31}", user) or user == "root":
        raise argparse.ArgumentTypeError("Use a regular account, e.g. user@marathon.local")
    try:
        address, _, zone = host.partition("%")
        if "%" in host and (":" not in address or not re.fullmatch(r"[a-zA-Z0-9_.-]+", zone)):
            raise ValueError
        ipaddress.ip_address(address)
    except ValueError:
        if len(host) > 253 or not all(
            re.fullmatch(r"[a-zA-Z0-9](?:[a-zA-Z0-9-]{0,61}[a-zA-Z0-9])?", label)
            for label in host.split(".")
        ):
            raise argparse.ArgumentTypeError("Expected user@hostname or user@IP") from None
    return value


def ssh(args, script, *, forward=False):
    command = [
        "ssh", "-F", os.devnull, "-T", "-a", "-x",
        "-o", "StrictHostKeyChecking=yes", "-o", "ConnectTimeout=10",
        "-o", "ServerAliveInterval=15", "-o", "ServerAliveCountMax=3",
        "-o", "PermitLocalCommand=no", "-o", "EscapeChar=none",
        "-p", str(args.port),
    ]
    if args.identity:
        command += ["-o", "IdentitiesOnly=yes", "-i", str(args.identity)]
    if forward:
        return command + ["-N", "-o", "ExitOnForwardFailure=yes", "-R",
                          "127.0.0.1:8081:127.0.0.1:8081", args.target]
    return command + [args.target, "sh -c " + shlex.quote(script)]


def require_marathon():
    return """set -eu
[ "$(id -u)" != 0 ] || { echo "Use the desktop account" >&2; exit 1; }
command -v marathon-shell-bin >/dev/null || { echo "No Marathon shell on target" >&2; exit 1; }
"""


def status(args):
    args.remote(require_marathon() + """
printf 'Marathon shell   %s\n' "$(command -v marathon-shell-bin)"
printf 'Architecture     %s\n' "$(uname -m)"
for tool in marathon-dev busctl journalctl; do
    if command -v "$tool" >/dev/null; then
        printf '%-16s available\n' "$tool"
    else
        printf '%-16s unavailable\n' "$tool"
    fi
done
""")


def diagnostics(args):
    args.remote(require_marathon() + """
uname -srm
if [ -r /etc/marathon/device-profile.conf ]; then
    grep '^DEVICE_ID=' /etc/marathon/device-profile.conf || :
fi
if [ -r /proc/meminfo ]; then grep -E '^(MemTotal|MemAvailable):' /proc/meminfo; fi
if [ -r /proc/loadavg ]; then awk '{print "Load averages:", $1, $2, $3}' /proc/loadavg; fi
if [ -r /proc/bus/input/devices ]; then
    if grep -q 'Name="och1970_holl_key"' /proc/bus/input/devices; then
        echo "R1 wheel input listed"
    else
        echo "R1 wheel input not listed"
    fi
fi
motor="not detected"
for node in /sys/bus/platform/drivers/step_motor_ms35774/*/of_node/compatible; do
    if [ -r "$node" ] && grep -q 'relmon,ms35774' "$node"; then
        motor=bound
        break
    fi
done
echo "R1 motor driver: $motor"
video=0
for node in /sys/class/video4linux/video*/name; do
    if [ -r "$node" ]; then video=$((video + 1)); fi
done
echo "V4L2 video nodes: $video"
df -Pk "$HOME" | awk 'NR==2 {print "Home volume free (KiB):", $4}'
""")


def launch(args):
    if not re.fullmatch(r"[A-Za-z0-9_][A-Za-z0-9_.-]{0,254}", args.app):
        raise ValueError("Expected an installed app ID")
    result = args.remote(require_marathon() + """
export XDG_RUNTIME_DIR="${XDG_RUNTIME_DIR:-/run/user/$(id -u)}"
busctl --user --timeout=10 call org.marathonos.Shell /org/marathonos/Shell/Navigation \
    org.marathonos.Shell.Navigation1 LaunchApp s """ + shlex.quote(args.app), capture=True)
    if result.stdout.strip() != "b true":
        raise ValueError("Shell declined the launch")
    print("Launch accepted by Marathon")


def install(args):
    path = args.package
    signature = Path(str(path) + ".minisig")
    if path.suffix != ".marathon" or not path.is_file() or not signature.is_file():
        raise ValueError("Expected a .marathon file and its adjacent .marathon.minisig")
    with signature.open("rb") as signer:
        data = signer.read(8193)
    if not 0 < len(data) <= 8192:
        raise ValueError("Expected a minisign signature of 1–8192 bytes")
    # The device verifies the signed bytes using its own trust store. Nothing
    # on the host extracts the archive or translates local paths into commands.
    script = require_marathon() + """
command -v marathon-dev >/dev/null || { echo "Install marathon-dev on the developer image" >&2; exit 1; }
umask 077
unset MARATHON_ALLOW_UNSIGNED
stage=$(mktemp -d /tmp/mdb.XXXXXXXX)
trap 'rm -rf -- "$stage"' EXIT
trap 'exit 1' HUP INT TERM
pkg="$stage/app.marathon"
printf '%s' """ + base64.b64encode(data).decode("ascii") + """ | base64 -d > "$pkg.minisig"
cat > "$pkg"
marathon-dev verify "$pkg"
marathon-dev install "$pkg"
"""
    with path.open("rb") as package:
        subprocess.run(ssh(args, script), stdin=package, check=True, timeout=300)


def logs(args):
    if not 0 <= args.lines <= 1000:
        raise ValueError("--lines must be between 0 and 1000")
    script = require_marathon() + (
        f"exec journalctl --no-pager -t marathon-shell -o short-iso -n {args.lines}"
        + ("" if args.once else " -f")
    )
    with subprocess.Popen(ssh(args, script), stdin=subprocess.DEVNULL, stdout=subprocess.PIPE) as proc:
        try:
            while chunk := proc.stdout.readline(65536):
                line = "".join(c for c in chunk.decode("utf-8", "replace") if c.isprintable())
                if args.match.casefold() in line.casefold():
                    print(line, flush=True)
            proc.wait()
        finally:
            if proc.poll() is None:
                proc.terminate()
        return proc.returncode


def metro_get(route):
    connection = http.client.HTTPConnection("127.0.0.1", 8081, timeout=4)
    try:
        connection.request("GET", route)
        response = connection.getresponse()
        body = response.read(262145)
        if response.status != 200 or len(body) > 262144:
            raise ValueError("Unexpected reply from local Metro")
        return body
    finally:
        connection.close()


def metro(args):
    if metro_get("/status").strip() != b"packager-status:running":
        raise ValueError("Start Metro on your computer on port 8081")
    if args.inspect:
        devices = json.loads(metro_get("/json/list"))
        if not isinstance(devices, list):
            raise ValueError("Metro returned an invalid inspector list")
        print(f"Local Metro inspector targets: {len(devices)} (all connected devices)")
        print("Press j in Metro to open DevTools for a compatible app.")
        # A local inspector list does not prove the selected phone is attached.
        return
    args.remote(require_marathon())
    print("Requesting device loopback port 8081. Press Ctrl+C to disconnect.", flush=True)
    subprocess.run(ssh(args, "", forward=True), stdin=subprocess.DEVNULL, check=True)


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("target", type=target, help="user@host with an already verified SSH host key")
    parser.add_argument("--identity", "-i", type=Path, help="SSH identity file")
    parser.add_argument("--port", "-p", type=int, default=22)
    commands = parser.add_subparsers(required=True, dest="command")

    def add(name, handler, description):
        item = commands.add_parser(name, help=description)
        item.set_defaults(handler=handler)
        return item

    add("status", status, "Verify Marathon and list device tools")
    add("diagnostics", diagnostics, "Read memory, storage, load and wheel availability")
    add("launch", launch, "Request a visible app launch").add_argument("app")
    add("install", install, "Install a trusted signed app").add_argument("package", type=Path)
    log = add("logs", logs, "Follow the Marathon journal")
    log.add_argument("--once", action="store_true")
    log.add_argument("--match", default="", help="Local case-insensitive text filter")
    log.add_argument("--lines", type=int, default=30)
    rn = add("metro", metro, "Forward device loopback to local Metro")
    rn.add_argument("--inspect", action="store_true", help="Only inspect the local Metro endpoint")
    from platforms.checks import register
    register(commands)
    args = parser.parse_args(argv)
    if not 1 <= args.port <= 65535:
        parser.error("Port must be between 1 and 65535")

    def remote(script, capture=False):
        return subprocess.run(ssh(args, script), stdin=subprocess.DEVNULL, text=True,
                              capture_output=capture, check=True, timeout=30)

    args.remote = remote
    try:
        return args.handler(args) or 0
    except KeyboardInterrupt:
        return 130
    except subprocess.CalledProcessError as error:
        print(f"Remote operation failed (exit {error.returncode}). Check access and target capabilities.",
              file=sys.stderr)
        return 1
    except subprocess.TimeoutExpired:
        print("Target timed out. Check connectivity and target state before retrying.", file=sys.stderr)
        return 1
    except (OSError, ValueError, http.client.HTTPException) as error:
        print(str(error), file=sys.stderr)
        return 1


if __name__ == "__main__":
    sys.exit(main())
