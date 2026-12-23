# SPDX-License-Identifier: MIT
"""The IMX351 camera's register tables, for the kernel driver, from the
module description in the Surface Duo's own vendor partition
(lib64/camera/com.qti.sensormodule.sony_imx351.bin).

From SurfaceDuoLinux's tools/imx351-firmware.py (MIT, copyright 2026 its
author). The values belong to Sony and Qualcomm: neither they nor the output
may be shipped.

Input: a list of register writes is an array of 80-byte entries (ten u64:
address, count, id, address type, data type, operation, has-delay, id + 1,
delay, id + 2), the last one cut to 64 bytes, followed by one 16-byte slot per
entry whose first u64 is the value.

Output: "IMX351R1", then per table a be16 count and count * (be16 address, u8
value). The first table holds the common settings, the rest one mode each.
"""
import struct

MODES = [(3712, 2784), (4032, 2784), (4032, 2268), (2784, 2784), (1920, 1080)]
FPS_30_LINES = {(4032, 2268): 5048, (1920, 1080): 2092}


def tables(data):
    n = len(data) // 8
    w = struct.unpack_from(f"<{n}Q", data)

    def entry(k):
        return (k + 8 <= n and w[k] <= 0xffff and w[k + 1] == 1 and w[k + 3] in (1, 2) and w[k + 4] in (1, 2)
                and w[k + 5] <= 3 and w[k + 6] <= 1 and w[k + 7] == w[k + 2] + 1)

    k = 0
    while k < n:
        if not entry(k):
            k += 1
            continue
        entries = [k]
        while entries[-1] + 20 <= n and w[entries[-1] + 9] == w[entries[-1] + 2] + 2 and entry(entries[-1] + 10):
            entries.append(entries[-1] + 10)
        pool = entries[-1] + 8
        if pool + 2 * len(entries) > n:
            break
        yield [(w[e], w[pool + 2 * i]) for i, e in enumerate(entries)]
        k = pool + 2 * len(entries)


def first_wins(registers):
    """A few addresses come twice, the second time as 0; the phone uses the first."""
    out = {}
    for address, value in registers:
        if value > 0xff:
            raise ValueError(f"value {value:#x} of register {address:#06x} is not a byte")
        out.setdefault(address, value)
    return out


def convert(data):
    common, modes = None, {}
    for registers in tables(data):
        if len(registers) < 100:
            continue
        table = first_wins(registers)
        if registers[0][0] == 0x0101:
            common = table
            continue
        if any(a not in table for a in (0x034c, 0x034d, 0x034e, 0x034f, 0x0340, 0x0341)):
            continue
        width, height, lines = (table[a] << 8 | table[a + 1] for a in (0x034c, 0x034e, 0x0340))
        if table.get(0x0220):  # HDR
            continue
        if FPS_30_LINES.get((width, height), lines) != lines:
            continue  # the same mode at a higher frame rate
        modes.setdefault((width, height), table)
    if not common:
        raise ValueError("no common register settings in the vendor's camera module")
    missing = [mode for mode in MODES if mode not in modes]
    if missing:
        raise ValueError(f"the vendor's camera module lacks the modes {missing}")
    out = b"IMX351R1"
    for table in [common, *(modes[mode] for mode in MODES)]:
        table = {a: v for a, v in table.items() if a != 0x0100}
        out += struct.pack(">H", len(table))
        out += b"".join(struct.pack(">HB", a, v) for a, v in table.items())
    return out
