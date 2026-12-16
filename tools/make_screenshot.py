"""Compose docs/screenshot.png from the host-side UI renderer.

Run from the project root:  python tools/make_screenshot.py
"""
import os
import sys

from PIL import Image

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
sys.stdout.reconfigure(encoding="utf-8")

import preview as P  # noqa: E402

SHOTS = [
    ("Дом — прогноз на неделю, облачная ночь",
     dict(weather="cloudy", night=True, cond="Облачно", pod="Вечер", time="21:03", temp=-2.3, hour=21.05),
     P.draw_home),
    ("Тепло — уставки дня и ночи",
     dict(weather="cloudy", night=True, cond="Облачно", pod="Вечер", time="21:04", temp=-2.3, hour=21.07),
     P.draw_heat),
    ("Дом — ясно, день",
     dict(weather="clear", night=False, cond="Ясно", pod="День", time="12:10", temp=-4.1, hour=12.17),
     P.draw_home),
]


def main():
    root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    out_dir = os.path.join(root, "docs")
    os.makedirs(out_dir, exist_ok=True)

    scale, pad = 2, 14
    tiles = []
    for _title, over, fn in SHOTS:
        st = dict(P.STATE)
        st.update(over)
        P.THEME = P.compute_theme(st["weather"], st["night"])
        cv = P.Canvas(P.SCR_W, P.SCR_H)
        fn(cv, st)
        tiles.append(cv.img.resize((P.SCR_W * scale, P.SCR_H * scale), Image.NEAREST))

    w = len(tiles) * (P.SCR_W * scale + pad) + pad
    h = P.SCR_H * scale + 2 * pad
    sheet = Image.new("RGB", (w, h), (12, 16, 24))
    for i, tile in enumerate(tiles):
        sheet.paste(tile, (pad + i * (P.SCR_W * scale + pad), pad))

    path = os.path.join(out_dir, "screenshot.png")
    sheet.save(path)
    print("saved", path)


if __name__ == "__main__":
    main()
