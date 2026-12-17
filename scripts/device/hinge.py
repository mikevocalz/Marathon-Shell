#!/usr/bin/env python3
"""Feed a calibrated Linux IIO hinge into the Marathon session."""
import argparse
import math
from pathlib import Path
import signal
import subprocess
import sys
import time

IIO = Path("/sys/bus/iio/devices")
PUBLISH = Path(__file__).with_name("fold-layout.sh")


def discover(root):
    """Only a uniquely labelled hinge, never the keyboard or display angle."""
    matches = []
    for label in root.glob("iio:device*/in_angl*_label"):
        try:
            if label.read_text().strip().lower() == "hinge":
                raw = label.with_name(label.name.removesuffix("_label") + "_raw")
                if raw.is_file():
                    matches.append(raw)
        except OSError:
            continue
    return matches[0] if len(matches) == 1 else None


def classify(raw, limits, previous, margin):
    # All calibration values use the channel's own raw units.
    opened, flat, folded = limits
    if not math.isfinite(raw) or raw < opened or raw >= folded:
        return "reset"
    if previous == "reset" and (raw < opened + margin or raw >= folded - margin):
        return "reset"
    threshold = flat - margin if previous == "FLAT" else flat + margin
    return "FLAT" if raw >= threshold else "HALF_OPENED"


def options(argv):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("orientation", choices=["VERTICAL", "HORIZONTAL"])
    parser.add_argument("geometry", nargs=4, type=int, metavar="PIXELS",
                        help="window width, height, hinge start, end in logical pixels")
    parser.add_argument("--limits", required=True, type=float, nargs=3,
                        metavar=("OPEN", "FLAT", "FOLDED_BACK"))
    parser.add_argument("--margin", type=float, default=0)
    parser.add_argument("--channel", type=Path, help="explicit angle sample file")
    args = parser.parse_args(argv)
    w, h, start, end = args.geometry
    if min(w, h) <= 0 or not 0 < start <= end < (w if args.orientation == "VERTICAL" else h):
        parser.error("invalid panel geometry")
    a, b, c = args.limits
    if not all(map(math.isfinite, args.limits)) or not 0 <= 2 * args.margin < min(b - a, c - b):
        parser.error("use increasing limits with room for hysteresis")
    return args


def run(args, root=IIO, sleep=time.sleep, publish=subprocess.run):
    previous = None
    channel = args.channel
    try:
        while True:
            channel = channel or discover(root)
            try:
                if channel is None:
                    raise ValueError
                angle = float(channel.read_text().strip())
                state = classify(angle, args.limits, previous, args.margin)
            except (OSError, ValueError):
                if previous != "reset":
                    print("Hinge unavailable. Returning to one pane.", file=sys.stderr)
                state = "reset"
                channel = args.channel
            if state != previous:
                event = ["reset"] if state == "reset" else [
                    args.orientation, *map(str, args.geometry), state]
                publish([str(PUBLISH), *event], check=True)
                previous = state
            sleep(0.2 if channel else 2)
    finally:
        publish([str(PUBLISH), "reset"], check=True)


if __name__ == "__main__":
    config = options(sys.argv[1:])
    signal.signal(signal.SIGTERM, signal.default_int_handler)
    try:
        run(config)
    except KeyboardInterrupt:
        pass
