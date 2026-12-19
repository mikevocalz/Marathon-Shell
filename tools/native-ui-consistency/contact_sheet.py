#!/usr/bin/env python3
"""Build one contact sheet per form-factor folder from its capture manifest.

Usage: contact_sheet.py <folder> [<folder> ...]

Each folder holds the PNGs and manifest-<profile>.json that capture_native.py
wrote. The sheet, contact-sheet.png, shows every captured image scaled to a
fixed thumbnail height with its file name, in manifest order, as a
256-colour PNG. Images are only
scaled for the sheet; the captures themselves are left untouched. Requires
Pillow.
"""

import json
import sys
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

THUMB_HEIGHT = 240
COLUMNS = 6
GAP = 12
LABEL = 28


def images(folder):
    for manifest in sorted(folder.glob("manifest*.json")):
        data = json.loads(manifest.read_text(encoding="utf-8"))
        for run in data.get("runs", []):
            if run.get("status") != "captured":
                continue
            for image in run.get("images", []):
                path = folder / image["file"]
                if path.is_file():
                    yield path


def sheet(folder):
    paths = list(dict.fromkeys(images(folder)))
    if not paths:
        print(f"{folder}: no captured images", file=sys.stderr)
        return False
    thumbs = []
    for path in paths:
        with Image.open(path) as source:
            image = source.convert("RGB")
        width = max(1, round(image.width * THUMB_HEIGHT / image.height))
        thumbs.append((path.name, image.resize((width, THUMB_HEIGHT), Image.LANCZOS)))
    cell = max(t.width for _, t in thumbs)
    rows = (len(thumbs) + COLUMNS - 1) // COLUMNS
    columns = min(COLUMNS, len(thumbs))
    canvas = Image.new("RGB", (GAP + columns * (cell + GAP), GAP + rows * (THUMB_HEIGHT + LABEL + GAP)),
                       (32, 32, 36))
    draw = ImageDraw.Draw(canvas)
    font = ImageFont.load_default()
    for index, (name, thumb) in enumerate(thumbs):
        x = GAP + (index % COLUMNS) * (cell + GAP)
        y = GAP + (index // COLUMNS) * (THUMB_HEIGHT + LABEL + GAP)
        canvas.paste(thumb, (x + (cell - thumb.width) // 2, y))
        draw.text((x, y + THUMB_HEIGHT + 6), name[:48], fill=(230, 230, 230), font=font)
    out = folder / "contact-sheet.png"
    # A 256-colour palette keeps a sheet of 30-plus frames near 1 MB; the
    # captures themselves stay full colour and match their manifest hashes.
    canvas.quantize(colors=256, method=Image.Quantize.MEDIANCUT).save(out, optimize=True)
    print(f"{out}: {len(thumbs)} images")
    return True


def main(argv):
    if len(argv) < 2:
        print(__doc__, file=sys.stderr)
        return 2
    results = [sheet(Path(folder)) for folder in argv[1:]]
    return 0 if all(results) else 1


if __name__ == "__main__":
    sys.exit(main(sys.argv))
