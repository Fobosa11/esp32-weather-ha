#!/usr/bin/env python3
"""Slice an AI-generated grid image into individual screen assets.

The concept sheets come as one big grid (4x4 seasons x time of day, 5x8 effect
frames...). This tool cuts every cell, crops it to the target aspect ratio
(centred) and rescales it, so the result drops straight into the firmware.

Examples
--------
    # 16 cottage backgrounds -> 240x116
    python tools/crop_grid.py raw/cottage.png --rows 4 --cols 4 \
        --size 240x116 --prefix bg --out assets/seasons

    # 8 rain frames -> 240x116 each (for a sprite animation)
    python tools/crop_grid.py raw/effects.png --rows 1 --cols 8 \
        --size 240x116 --prefix rain --out assets/rain --crop top
"""
import argparse
import os
from PIL import Image


def center_crop(img, ratio, anchor="center"):
    w, h = img.size
    if w / h > ratio:
        new_w = int(h * ratio)
        left = (w - new_w) // 2
        return img.crop((left, 0, left + new_w, h))
    new_h = int(w / ratio)
    if anchor == "top":
        top = 0
    elif anchor == "bottom":
        top = h - new_h
    else:
        top = (h - new_h) // 2
    return img.crop((0, top, w, top + new_h))


def main():
    ap = argparse.ArgumentParser(description=__doc__,
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("source")
    ap.add_argument("--rows", type=int, default=1)
    ap.add_argument("--cols", type=int, default=1)
    ap.add_argument("--size", default="240x116")
    ap.add_argument("--prefix", default="tile")
    ap.add_argument("--out", default="assets")
    ap.add_argument("--crop", choices=["center", "top", "bottom"], default="center")
    ap.add_argument("--gutter", type=int, default=0,
                    help="px of border/margin around every cell to trim")
    ap.add_argument("--start", type=int, default=0,
                    help="first index written into the file name")
    args = ap.parse_args()

    tw, th = (int(v) for v in args.size.lower().split("x"))
    img = Image.open(args.source).convert("RGBA")
    cw, ch = img.width // args.cols, img.height // args.rows
    os.makedirs(args.out, exist_ok=True)

    ratio = tw / th
    idx = args.start
    for r in range(args.rows):
        for c in range(args.cols):
            box = (c * cw + args.gutter, r * ch + args.gutter,
                   (c + 1) * cw - args.gutter, (r + 1) * ch - args.gutter)
            cell = img.crop(box)
            cell = center_crop(cell, ratio, args.crop)
            cell = cell.resize((tw, th), Image.LANCZOS)
            name = f"{args.prefix}_{idx:02d}.png"
            cell.save(os.path.join(args.out, name))
            idx += 1

    print(f"{idx - args.start} images -> {args.out} ({tw}x{th})")


if __name__ == "__main__":
    main()
