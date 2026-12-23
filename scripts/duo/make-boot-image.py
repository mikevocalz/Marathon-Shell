#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Make the Android boot image the Surface Duo's own bootloader (ABL) starts
with `fastboot boot`.

  make-boot-image.py KERNEL DTB RAMDISK OUT --cmdline "..."

KERNEL is the arm64 Image (/boot/vmlinuz of linux-surface-duo), RAMDISK a
compressed cpio. The header values and what ABL wants of the device tree come
from SurfaceDuoLinux's tools (MIT, LICENSE.SurfaceDuoLinux) and Linux Duo
Bench's notes:

- header version 2, with the addresses the stock boot image has;
- under about 60 MiB of kernel in memory and well under 40 MiB of ramdisk;
- the SoC and board ids, on which ABL picks a device tree;
- a node named exactly /memory, which ABL fills in;
- a target for every label the phone's own overlay names, as ABL refuses a
  tree its overlay does not apply to. They all land in one disabled node.
"""
import argparse
import gzip
import hashlib
import re
import struct
import subprocess
import sys
from pathlib import Path

PAGE = 4096
KERNEL_AT, RAMDISK_AT, TAGS_AT, DTB_AT = 0x00008000, 0x01000000, 0x00000100, 0x01F00000
# Android 11, patch level 2023-08: the last stock release.
OS_VERSION = (11 << 25) | (23 << 4) | 8
HEADER = "<8s10I16s512s32s1024sIQIIQ"
HEADER_SIZE = 1660
KERNEL_MAX = 60 << 20
RAMDISK_MAX = 36 << 20
SINK = "abl-overlay-sink"


def dtc(tree, source, target):
    return subprocess.run(["dtc", "-q", "-I", source, "-O", target, "-o", "-", "-"],
                          input=tree, capture_output=True, check=True).stdout


def adapt(dts, labels):
    """DTS, a decompiled device tree, as ABL takes it."""
    dts, memory = re.subn(r"\n\tmemory@[0-9a-f]+ \{.*?\n\t\};",
                          '\n\tmemory {\n\t\tdevice_type = "memory";\n\t\treg = <0x00 0x80000000 0x00 0x00>;\n\t};',
                          dts, flags=re.S)
    if memory != 1:
        raise ValueError(f"the device tree has {memory} top-level memory nodes, not one")
    if "\n\t__symbols__ {" in dts:
        raise ValueError("the device tree already has __symbols__")
    dts = re.sub(r"\n\tqcom,(msm|board)-id = <[^>]*>;", "", dts)
    # ABL leaves no framebuffer where the UEFI firmware does.
    dts = re.sub(r'\n(\t+)framebuffer@[0-9a-f]+ \{\n\t+compatible = "simple-framebuffer";.*?\n\1\};', "", dts,
                 flags=re.S)
    phandle = max((int(x, 16) for x in re.findall(r"\bphandle = <0x([0-9a-f]+)>", dts)), default=0) + 1
    sink = "".join(f"\t\t{label} {{\n\t\t\tphandle = <{phandle + i:#x}>;\n\t\t}};\n" for i, label in enumerate(labels))
    symbols = "".join(f'\t\t{label} = "/{SINK}/{label}";\n' for label in labels)
    ids = "\tqcom,msm-id = <0x153 0x20000>;\n\tqcom,board-id = <0x00 0x00>;\n"
    nodes = f'\n\t{SINK} {{\n\t\tstatus = "disabled";\n{sink}\t}};\n\n\t__symbols__ {{\n{symbols}\t}};\n'
    start, end = dts.index("/ {\n") + 4, dts.rindex("};")
    return dts[:start] + ids + dts[start:end] + nodes + dts[end:]


def memory_size(kernel):
    """The memory an arm64 Image takes, from its header."""
    if kernel[56:60] != b"ARM\x64":
        raise ValueError("the kernel is not an arm64 Image")
    return struct.unpack_from("<Q", kernel, 16)[0]


def image(kernel, ramdisk, dtb, cmdline):
    size = memory_size(kernel)
    if size >= KERNEL_MAX:
        raise ValueError(f"the kernel takes {size} bytes of memory; ABL's limit is about {KERNEL_MAX}")
    if len(ramdisk) >= RAMDISK_MAX:
        raise ValueError(f"the ramdisk is {len(ramdisk)} bytes; ABL refuses one near 40 MiB")
    line = cmdline.encode()
    if len(line) >= 512 + 1024:
        raise ValueError("the command line is over 1535 bytes")
    packed = gzip.compress(kernel, 9, mtime=0)
    digest = hashlib.sha1()
    for part in (packed, ramdisk, b"", b"", dtb):
        digest.update(part + struct.pack("<I", len(part)))
    header = struct.pack(HEADER, b"ANDROID!", len(packed), KERNEL_AT, len(ramdisk), RAMDISK_AT, 0, 0, TAGS_AT, PAGE, 2,
                         OS_VERSION, b"", line[:511], digest.digest(), line[511:], 0, 0, HEADER_SIZE, len(dtb), DTB_AT)
    return b"".join(part.ljust(-(-len(part) // PAGE) * PAGE, b"\0") for part in (header, packed, ramdisk, dtb))


def main(argv):
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    for name in ("kernel", "dtb", "ramdisk", "out"):
        parser.add_argument(name, type=Path)
    parser.add_argument("--cmdline", required=True)
    parser.add_argument("--labels", type=Path, default=Path(__file__).with_name("abl-overlay-labels.txt"))
    args = parser.parse_args(argv)
    dts = dtc(args.dtb.read_bytes(), "dtb", "dts").decode()
    dtb = dtc(adapt(dts, args.labels.read_text().split()).encode(), "dts", "dtb")
    try:
        made = image(args.kernel.read_bytes(), args.ramdisk.read_bytes(), dtb, args.cmdline)
    except ValueError as error:
        sys.exit(f"error: {error}")
    args.out.write_bytes(made)
    print(f"{args.out}: {len(made)} bytes, sha256 {hashlib.sha256(made).hexdigest()}")


if __name__ == "__main__":
    main(sys.argv[1:])
