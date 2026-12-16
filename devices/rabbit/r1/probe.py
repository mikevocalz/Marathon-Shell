"""Read a small allowlist on an already authorized Android device. No rooting."""
import json
import re
import subprocess
import sys


def inspect(read):
    board = read("getprop", "ro.board.platform")
    device = read("getprop", "ro.product.device")
    if board.lower() != "mt6765" or device.lower() not in {"r1", "rabbit_r1"}:
        raise ValueError("Unrecognized board or product. Stopping after identity check.")
    result = {"platform": board, "device": device}
    for key in ("ro.product.cpu.abi", "ro.build.version.release", "ro.boot.slot_suffix"):
        result[key] = read("getprop", key)
    for key in ("size", "density"):
        result[key] = read("wm", key)
    # Never retain event streams, serials, account data or unrelated input names.
    inputs = read("cat", "/proc/bus/input/devices")
    result["wheel_listed"] = bool(re.search(r'^N: Name="och1970_holl_key"$', inputs, re.M))
    return result


def adb(*args):
    return subprocess.run(["adb", "shell", *args], timeout=10, text=True,
                          check=True, stdout=subprocess.PIPE).stdout.strip()


if __name__ == "__main__":
    try:
        print(json.dumps(inspect(adb), indent=2))
    except (OSError, subprocess.SubprocessError, ValueError) as error:
        sys.exit(f"R1 probe unavailable: {error}")
