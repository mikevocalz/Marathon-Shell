"""Reproduce the empty R1 journal as an offline Android sparse file."""
import argparse
import hashlib
import os
from pathlib import Path
import struct
import subprocess
import tempfile

BLOCK = 4096
USERDATA_BYTES = 115361153024
PREFIX_SHA = "03e7b21f3116e435e2dc0fd8f8477175467915d02651862cc3d12139d0685beb"
SPARSE_SHA = "bad42576945d25335348e5bb42de880348d796f961bef5b6dc548b5beb109612"
RAW, FILL, SKIP = 0xCAC1, 0xCAC2, 0xCAC3


def encode(prefix):
    if len(prefix) != 22 * 1024**2 or hashlib.sha256(prefix).hexdigest() != PREFIX_SHA:
        raise ValueError("Unexpected journal layout or nonempty prefix")
    chunks = []
    for start in range(0, len(prefix), BLOCK):
        block = prefix[start:start + BLOCK]
        kind = RAW if any(block) else FILL
        if not chunks or chunks[-1][0] != kind:
            chunks.append([kind, 0, bytearray(4 if kind == FILL else 0)])
        chunks[-1][1] += 1
        if kind == RAW:
            chunks[-1][2].extend(block)
    # DONT_CARE is intentionally not a secure erase.
    chunks.append((SKIP, (USERDATA_BYTES - len(prefix)) // BLOCK, b""))
    data = bytearray(struct.pack("<I4H4I", 0xED26FF3A, 1, 0, 28, 12,
                                 BLOCK, USERDATA_BYTES // BLOCK, len(chunks), 0))
    for kind, blocks, body in chunks:
        data.extend(struct.pack("<2H2I", kind, 0, blocks, 12 + len(body)))
        data.extend(body)
    if hashlib.sha256(data).hexdigest() != SPARSE_SHA:
        raise ValueError("Unexpected sparse image digest")
    return data


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("reopen", type=Path, help="Host mmkv-reopen executable")
    parser.add_argument("output", type=Path, nargs="?", help="New .img file. Omit to check only.")
    args = parser.parse_args()
    if args.output and args.output.suffix != ".img":
        parser.error("The output must be a new .img file")
    directory = args.output.parent if args.output else Path.cwd()
    with tempfile.TemporaryDirectory(dir=directory) as tmp:
        prefix = Path(tmp) / "empty.img"
        subprocess.run([args.reopen.resolve(), "--empty-image", prefix], check=True)
        image = encode(prefix.read_bytes())
        if args.output:
            # Same-directory hard link publishes only a complete file and never
            # replaces an existing name, including a symlink or a device node.
            candidate = Path(tmp) / "sparse.img"
            with candidate.open("xb") as f:
                f.write(image)
                f.flush()
                os.fsync(f.fileno())
            os.link(candidate, args.output)
    print("PASS empty R1 journal and sparse layout", USERDATA_BYTES, "bytes", SPARSE_SHA)


if __name__ == "__main__":
    main()
