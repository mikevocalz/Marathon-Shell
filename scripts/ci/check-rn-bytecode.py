#!/usr/bin/env python3
"""Fail when a React Native bundle and the host disagree on Hermes bytecode.

Usage: check-rn-bytecode.py <rnqnx-runtime.json> <bundle.hbc>...

The host runs exactly one Hermes bytecode version, written as
hermesBytecodeVersion in the rnqnx-runtime.json beside it. A bundle compiled
for another version is refused at launch (rn-bytecode-mismatch in
crates/marathon-apps/src/react_native.rs), so the image must never pair them.
"""

import json
import struct
import sys

# The first eight bytes of a Hermes bytecode file, little-endian; the same
# constant as HERMES_MAGIC in crates/marathon-apps/src/react_native.rs.
HERMES_MAGIC = 0x1F1903C103BC1FC6


def bundle_version(path):
    with open(path, "rb") as handle:
        header = handle.read(12)
    if len(header) < 12:
        raise ValueError(f"{path}: shorter than a Hermes header")
    magic, version = struct.unpack("<QI", header)
    if magic != HERMES_MAGIC:
        raise ValueError(f"{path}: not Hermes bytecode")
    return version


def host_version(path):
    with open(path, encoding="utf-8") as handle:
        runtime = json.load(handle)
    if runtime.get("schema") != "rnqnx-runtime/v1":
        raise ValueError(f"{path}: schema is not rnqnx-runtime/v1")
    version = runtime.get("hermesBytecodeVersion")
    if not isinstance(version, int) or isinstance(version, bool) or version < 1:
        raise ValueError(f"{path}: hermesBytecodeVersion is not a positive integer")
    return version


def main(argv):
    if len(argv) < 3:
        print(__doc__.strip().splitlines()[2], file=sys.stderr)
        return 2
    try:
        host = host_version(argv[1])
        failed = False
        for bundle in argv[2:]:
            version = bundle_version(bundle)
            if version == host:
                print(f"PASS {bundle}: Hermes bytecode {version}, the host runs {host}")
            else:
                print(f"FAIL {bundle}: Hermes bytecode {version}, the host runs {host}")
                failed = True
    except (OSError, ValueError, json.JSONDecodeError) as error:
        print(f"FAIL {error}")
        return 1
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
