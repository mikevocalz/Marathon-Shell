"""Exercise the display handoff offline with the user's own R1 stock image."""
from pathlib import Path
import hashlib
import subprocess
import sys
import tempfile


def make_masks(image):
    expected = "534c72bea2bbb2173786594f650c2c1ec454258aefaa05de699349e26b71417e"
    if hashlib.sha256(image).hexdigest() != expected:
        raise ValueError("Expected an unmodified R1 v0.8.293 lk image")
    text = image[image.index(b"Orange State"):image.index(b"Red State")]
    lines = text.replace(b"\0", b"").strip().splitlines()
    if list(map(len, lines)) != [12, 0, 50, 34]:
        raise ValueError("Unexpected console layout")
    glyph_a = bytes.fromhex("000010386cc6c6fec6c6c6c600000000")
    base = image.index(glyph_a) - 16 * ord("A")
    mask = bytes(image[base + 16 * code + row]
                 for line in lines for row in range(16) for code in line.ljust(60))
    reverse = bytes(int(f"{b:08b}"[::-1], 2) for b in range(256))
    return mask, mask.translate(reverse)


def main():
    if len(sys.argv) != 2:
        sys.exit("Usage: python3 tests/check-display.py PATH_TO_STOCK_LK_IMG")
    masks = make_masks(Path(sys.argv[1]).read_bytes())
    with tempfile.TemporaryDirectory() as tmp:
        files = [Path(tmp) / name for name in ("msb", "lsb")]
        for path, mask in zip(files, masks):
            path.write_bytes(mask)
        test = Path(tmp) / "check-display"
        source = Path(__file__).with_suffix(".c")
        subprocess.run(["cc", "-std=c11", "-O2", "-Wall", "-Wextra", "-Werror",
                        "-fsanitize=address,undefined", source, "-o", test], check=True)
        subprocess.run([test, *files], check=True)
        ovl = Path(tmp) / "check-ovl"
        subprocess.run(["cc", "-std=c11", "-O2", "-Wall", "-Wextra", "-Werror",
                        "-Wno-unused-function", "-fsanitize=address,undefined",
                        source.with_name("check-ovl.c"), "-o", ovl], check=True)
        subprocess.run([ovl], check=True)


if __name__ == "__main__":
    main()
