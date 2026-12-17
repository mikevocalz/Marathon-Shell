"""Embed the DOM module as source. Never load bytecode from a website."""
from pathlib import Path
from hashlib import sha256
import sys

bundle = Path(sys.argv[1]).read_bytes()
if sha256(bundle).hexdigest() != "0f4d0c736eac11c98c1d7b7a041a0c36c8d5aa706dfeae64d84747d8b333f3d3":
    raise SystemExit("Use the unmodified linkedom 0.18.15 worker.js from npm")
# The bundle uses Intl only for CSS numbers. Keep its formatter private
# to this module so scripts can still feature-detect missing Intl support.
formatter = b"""const Intl = globalThis.Intl || {
  NumberFormat: class { format(n) { return String(Number(n.toFixed(6))) } }
};\n"""
source = formatter + bundle + b"\n" + Path(sys.argv[2]).read_bytes()
with Path(sys.argv[3]).open("w") as output:
    output.write("static const char module_source[] = {\n")
    for offset in range(0, len(source), 32):
        output.write(",".join(map(str,source[offset:offset + 32])) + ",\n")
    output.write("0};\n")
