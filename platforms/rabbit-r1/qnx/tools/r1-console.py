#!/usr/bin/env python3
"""Follow Marathon's private, read-only USB diagnostics. No interface claim or OUT requests."""
import argparse
import struct
import sys
import time

IDENT = b"Marathon-QNX-R1/1"
DEPTH = 32


def read(dev, seq=0):
    packet = bytes(dev.ctrl_transfer(0xC0, 0x54 if seq else 0x53,
                                     seq & 65535, seq >> 16, 64, timeout=750))
    if len(packet) != 64:
        raise ValueError("short USB reply")
    last, value, payload = struct.unpack("<II56s", packet)
    if not seq:
        if payload != IDENT.ljust(56, b"\0"):
            raise ValueError("another device answered the console request")
        return last, value
    if value != seq or last < seq or last - seq >= DEPTH:
        raise ValueError("console changed during read")
    text = payload.partition(b"\0")[0]
    if not text or any(c < 32 or c > 126 for c in text):
        raise ValueError("invalid diagnostic message")
    return text.decode("ascii")


def snapshot(dev, previous=None):
    last, uptime = read(dev)
    cursor = previous[0] if previous and previous[1] <= uptime and previous[0] <= last else 0
    first = max(cursor + 1, last - DEPTH + 1)
    records = [read(dev, n) for n in range(first, last + 1)]
    if first > cursor + 1:
        records.insert(0, f"{first - cursor - 1} older events expired")
    return (last, uptime), records


def select(devices):
    matches = [d for d in devices if d.bcdDevice == 0x0101 and
               d.bMaxPacketSize0 == 64 and d.bNumConfigurations == 1]
    if len(matches) != 1:
        raise ValueError("multiple lab devices" if matches else "waiting for Marathon USB")
    return matches[0]


def main():
    import usb.core
    import usb.util
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--once", action="store_true", help="read once and exit")
    args = parser.parse_args()
    previous = error = dev = None
    try:
        while True:
            try:
                if dev is None:
                    dev = select(usb.core.find(find_all=True, idVendor=0x1209, idProduct=1))
                state, records = snapshot(dev, previous)
                if previous is None or state[1] < previous[1]:
                    print(f"Marathon QNX connected, uptime {state[1]}s", flush=True)
                for line in records:
                    print(line, flush=True)
                previous, error = state, None
                if args.once:
                    return 0
            except (usb.core.USBError, ValueError, OSError) as exc:
                if str(exc) != error:
                    error = str(exc)
                    print(error, file=sys.stderr, flush=True)
                if dev is not None:
                    usb.util.dispose_resources(dev)
                dev = previous = None
                if args.once:
                    return 1
            time.sleep(0.5)
    finally:
        if dev is not None:
            usb.util.dispose_resources(dev)


if __name__ == "__main__":
    try:
        sys.exit(main())
    except KeyboardInterrupt:
        pass
