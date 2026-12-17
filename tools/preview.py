"""Render a 1:1 mockup of the ESP32 UI so layout can be checked on the host.

Uses the real bitmap fonts from src/fonts.h and mirrors the drawing code in
src/main.cpp (same coordinates, same colours, same order). Output: PNGs in
tools/preview/.
"""
import os
import re
import sys
import math

from PIL import Image, ImageDraw

sys.stdout.reconfigure(encoding="utf-8")

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
SRC = os.path.join(ROOT, "src", "fonts.h")
OUT = os.path.join(HERE, "preview")

SCR_W, SCR_H, SKY_H = 240, 320, 128
NAV_Y = 286
ROW0, ROW_H = 152, 19
HEAT_TITLE_Y = 130
HEAT_Y1, HEAT_Y2, HEAT_H = 160, 226, 58

PLATE_TL = (4, 3, 88, 36)
PLATE_TR = (148, 3, 88, 36)
PLATE_B = (4, 94, 232, 32)

src = open(SRC, encoding="utf-8").read()


def grab(font, name):
    m = re.search(r"\b" + font + "_" + name + r"\[\]\s*=\s*\{(.*?)\};", src, re.S)
    body = m.group(1)
    if name == "cp":
        return [int(x, 16) for x in re.findall(r"0x[0-9A-Fa-f]+", body)]
    return [int(x) for x in re.findall(r"-?\d+", body)]


FONTS = {}
for fname in ["f10", "f12", "f16", "f22", "f34"]:
    m = re.search(r"BitmapFont " + fname + r" = \{[^}]*?(\d+),\s*(\d+),\s*(\d+)\s*\};", src)
    f = dict(
        cp=grab(fname, "cp"), w=grab(fname, "w"), h=grab(fname, "h"),
        ox=grab(fname, "ox"), oy=grab(fname, "oy"), adv=grab(fname, "adv"),
        off=grab(fname, "off"), bits=grab(fname, "bits"),
        # struct tail is: count, ascent, lineHeight
        asc=int(m.group(2)), lh=int(m.group(3)),
    )
    f["idx"] = {cp: i for i, cp in enumerate(f["cp"])}
    FONTS[fname] = f


# ------------------------------- colour ------------------------------------
def c565(r, g, b):
    return ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3)


def to888(c):
    r = (c >> 11) & 0x1F
    g = (c >> 5) & 0x3F
    b = c & 0x1F
    return ((r << 3) | (r >> 2), (g << 2) | (g >> 4), (b << 3) | (b >> 2))


def parts(c):
    return ((c >> 11) & 0x1F) << 3, ((c >> 5) & 0x3F) << 2, (c & 0x1F) << 3


def pack(r, g, b):
    r = max(0, min(255, int(round(r))))
    g = max(0, min(255, int(round(g))))
    b = max(0, min(255, int(round(b))))
    return c565(r, g, b)


def mix(a, b, t):
    if t <= 0:
        return a
    if t >= 1:
        return b
    ar, ag, ab = parts(a)
    br, bg, bb = parts(b)
    return pack(ar + (br - ar) * t, ag + (bg - ag) * t, ab + (bb - ab) * t)


def blend565(bg, fg, a4):
    if a4 == 0:
        return bg
    if a4 >= 15:
        return fg
    br, bgc, bb = parts(bg)
    fr, fgc, fb = parts(fg)
    return pack(br + (fr - br) * a4 / 15, bgc + (fgc - bgc) * a4 / 15,
                bb + (fb - bb) * a4 / 15)


C_PANEL = 0x0884
C_WHITE = 0xFFFF
C_CARD = 0x10E5
C_CARD2 = 0x1948
C_TEXT = 0xEF9F
C_SUB = 0xBE5C
C_ACCENT = 0xFDC9
C_WARM = 0xFB4B
C_COLD = 0x7DBF
C_GOOD = 0x6F14
C_WARN = 0xFE6A
C_BAND = 0x0042
C_DIM = 0xCF1E


# ------------------------------- canvas ------------------------------------
class Canvas:
    """Pixel buffer with a tiny subset of the TFT_eSPI API."""

    def __init__(self, w, h):
        self.w, self.h = w, h
        self.img = Image.new("RGB", (w, h), to888(C_PANEL))
        self.px = self.img.load()

    def pixel(self, x, y, c):
        if 0 <= x < self.w and 0 <= y < self.h:
            self.px[int(x), int(y)] = to888(c)

    def fill_rect(self, x, y, w, h, c):
        col = to888(c)
        x0, y0 = max(0, x), max(0, y)
        x1, y1 = min(self.w, x + w), min(self.h, y + h)
        if x1 <= x0 or y1 <= y0:
            return
        for yy in range(y0, y1):
            for xx in range(x0, x1):
                self.px[xx, yy] = col

    def fill_hline(self, x, y, w, c):
        self.fill_rect(x, y, w, 1, c)

    def fill_circle(self, cx, cy, r, c):
        col = to888(c)
        cx, cy, r = int(round(cx)), int(round(cy)), int(round(r))
        for yy in range(cy - r, cy + r + 1):
            if yy < 0 or yy >= self.h:
                continue
            dy = yy - cy
            dx = int(math.sqrt(max(0, r * r - dy * dy)))
            x0 = max(0, cx - dx)
            x1 = min(self.w - 1, cx + dx)
            for xx in range(x0, x1 + 1):
                self.px[xx, yy] = col

    def fill_round_rect(self, x, y, w, h, r, c):
        col = to888(c)
        r = min(r, w // 2, h // 2)
        for yy in range(y, y + h):
            if yy < 0 or yy >= self.h:
                continue
            inset = 0
            if r > 0 and yy - y < r:
                dy = r - (yy - y) - 0.5
                inset = int(round(r - math.sqrt(max(0.0, r * r - dy * dy))))
            elif r > 0 and yy - y >= h - r:
                dy = (yy - y) - (h - r) + 0.5
                inset = int(round(r - math.sqrt(max(0.0, r * r - dy * dy))))
            x0 = max(0, x + inset)
            x1 = min(self.w - 1, x + w - 1 - inset)
            for xx in range(x0, x1 + 1):
                self.px[xx, yy] = col

    def draw_round_rect(self, x, y, w, h, r, c):
        """1px outline of the same rounded rectangle."""
        col = to888(c)
        r = min(r, w // 2, h // 2)
        for yy in range(y, y + h):
            if yy < 0 or yy >= self.h:
                continue
            inset = 0
            if r > 0 and yy - y < r:
                dy = r - (yy - y) - 0.5
                inset = int(round(r - math.sqrt(max(0.0, r * r - dy * dy))))
            elif r > 0 and yy - y >= h - r:
                dy = (yy - y) - (h - r) + 0.5
                inset = int(round(r - math.sqrt(max(0.0, r * r - dy * dy))))
            for xx in (x + inset, x + inset + 1, x + w - 1 - inset, x + w - 2 - inset):
                if 0 <= xx < self.w:
                    self.px[xx, yy] = col

    def draw_line(self, x0, y0, x1, y1, c):
        col = to888(c)
        x0, y0, x1, y1 = int(round(x0)), int(round(y0)), int(round(x1)), int(round(y1))
        dx, dy = abs(x1 - x0), -abs(y1 - y0)
        sx = 1 if x0 < x1 else -1
        sy = 1 if y0 < y1 else -1
        err = dx + dy
        while True:
            if 0 <= x0 < self.w and 0 <= y0 < self.h:
                self.px[x0, y0] = col
            if x0 == x1 and y0 == y1:
                break
            e2 = 2 * err
            if e2 >= dy:
                err += dy
                x0 += sx
            if e2 <= dx:
                err += dx
                y0 += sy

    def fill_triangle(self, p0, p1, p2, c):
        col = to888(c)
        xs = [p0[0], p1[0], p2[0]]
        ys = [p0[1], p1[1], p2[1]]
        for yy in range(int(min(ys)), int(max(ys)) + 1):
            if yy < 0 or yy >= self.h:
                continue
            spans = []
            for (ax, ay), (bx, by) in ((p0, p1), (p1, p2), (p2, p0)):
                if ay == by:
                    continue
                if min(ay, by) <= yy <= max(ay, by):
                    t = (yy - ay) / (by - ay)
                    spans.append(ax + (bx - ax) * t)
            if len(spans) < 2:
                continue
            for xx in range(max(0, int(min(spans))), min(self.w - 1, int(max(spans))) + 1):
                self.px[xx, yy] = col


def text_draw(cv, fname, x, y, s, fg, bg):
    f = FONTS[fname]
    baseline = y + f["asc"]
    pen = x
    for ch in s:
        i = f["idx"].get(ord(ch))
        if i is None:
            i = f["idx"].get(0x3F)
            if i is None:
                pen += f["asc"] // 2
                continue
        gw, gh = f["w"][i], f["h"][i]
        if gw and gh:
            gx = pen + f["ox"][i]
            gy = baseline + f["oy"][i]
            off = f["off"][i]
            pal = [blend565(bg, fg, k) for k in range(16)]
            for row in range(gh):
                for col in range(gw):
                    idx = row * gw + col
                    byte = f["bits"][off + (idx >> 1)]
                    a = (byte & 0x0F) if (idx & 1) else (byte >> 4)
                    if a:
                        cv.pixel(gx + col, gy + row, pal[a])
        pen += f["adv"][i]
    return pen


def tw(fname, s):
    f = FONTS[fname]
    return sum(f["adv"][f["idx"].get(ord(ch), 0)] for ch in s)


def text_centered(cv, fname, cx, cy, s, fg, bg):
    text_draw(cv, fname, cx - tw(fname, s) // 2, cy - FONTS[fname]["asc"] // 2 + 1, s, fg, bg)


# ------------------------------- sky ---------------------------------------
STATE = dict(weather="cloudy", night=True, temp=-2.3, hum=90, room=22.6,
             cond="Облачно", time="21:03", date="Ср 16.12", pod="Вечер")


def compute_theme(kind, night):
    if night:
        top, bot = c565(8, 12, 34), c565(26, 34, 72)
        if kind in ("clear", "partly"):
            top, bot = c565(8, 12, 34), c565(26, 34, 72)
    else:
        top, bot = c565(30, 110, 194), c565(150, 204, 236)
    table = {
        "cloudy": ((30, 38, 56), (56, 66, 92)) if night else ((58, 74, 98), (118, 136, 162)),
        "rain": ((20, 28, 44), (42, 52, 76)) if night else ((40, 52, 74), (90, 108, 136)),
        "storm": ((14, 20, 34), (32, 40, 62)) if night else ((30, 38, 58), (74, 88, 114)),
        "snow": ((36, 44, 64), (62, 74, 100)) if night else ((70, 84, 108), (138, 152, 174)),
        "fog": ((40, 46, 60), (66, 74, 92)) if night else ((78, 90, 106), (142, 154, 170)),
        "partly": ((10, 16, 44), (34, 44, 86)) if night else ((34, 112, 196), (152, 206, 238)),
    }
    if kind in table:
        t, b = table[kind]
        top = mix(top, c565(*t), 0.85)
        bot = mix(bot, c565(*b), 0.85)
    return top, bot


def sky_at(y):
    top, bot = THEME
    y = max(0, min(SKY_H - 1, y))
    return mix(top, bot, y / SKY_H)


def cloud_pal(kind, night):
    day = {
        "clear": ((238, 244, 252), (198, 212, 232), (252, 253, 255), (176, 192, 216)),
        "partly": ((228, 236, 248), (186, 200, 220), (246, 250, 255), (164, 180, 204)),
        "rain": ((146, 154, 172), (112, 120, 138), (168, 176, 192), (96, 104, 122)),
        "storm": ((120, 126, 146), (90, 96, 116), (142, 148, 166), (76, 82, 102)),
        "snow": ((198, 206, 220), (166, 176, 194), (216, 222, 232), (146, 156, 176)),
        "fog": ((188, 194, 204), (162, 170, 182), (206, 212, 220), (148, 156, 168)),
        "cloudy": ((176, 184, 200), (140, 150, 168), (196, 204, 218), (120, 130, 148)),
    }
    night_tab = {
        "clear": ((64, 72, 92), (46, 52, 70), (86, 96, 118), (36, 42, 56)),
        "partly": ((66, 74, 94), (48, 54, 72), (88, 98, 120), (38, 44, 58)),
        "rain": ((58, 66, 86), (42, 48, 66), (78, 88, 108), (30, 36, 50)),
        "storm": ((48, 54, 72), (34, 40, 56), (64, 72, 92), (24, 28, 40)),
        "snow": ((96, 106, 126), (72, 80, 100), (120, 130, 150), (56, 64, 84)),
        "fog": ((86, 92, 104), (66, 72, 84), (106, 112, 124), (52, 58, 70)),
        "cloudy": ((72, 82, 102), (54, 62, 80), (94, 104, 126), (40, 46, 60)),
    }
    table = night_tab if night else day
    return tuple(c565(*rgb) for rgb in table[kind])


CLOUD_MAX = 14
CLOUDS = []
for i in range(CLOUD_MAX):
    far = i < 6
    CLOUDS.append(dict(
        x=-230 + i * 38, far=far,
        y=(32 + (i * 5) % 7 - 3) if far else (50 + (i * 7) % 12 - 4),
        w=(78 + (i * 11) % 43) if far else (108 + (i * 13) % 63),
        h=(17 + (i * 7) % 6) if far else (23 + (i * 5) % 10),
        speed=(1.6 + ((i * 3) % 18) / 10.0) if far else (3.0 + ((i * 7) % 30) / 10.0),
    ))


def cloud_blob(cv, x, y, w, h, pal):
    body, base, hi, dark = pal
    x, y, w, h = int(x), int(y), int(w), int(h)
    w = max(16, w)
    h = max(14, h)
    r = h // 2
    by = y + h - r
    cv.fill_circle(x + int(w * 0.18), by, r, body)
    cv.fill_circle(x + int(w * 0.42), by - 3, r + 3, hi)
    cv.fill_circle(x + int(w * 0.66), by - 1, r + 1, body)
    cv.fill_circle(x + int(w * 0.86), by, r - 1, body)
    cv.fill_round_rect(x + 2, by, w - 4, r + 1, r // 2, body)
    cv.fill_round_rect(x + int(w * 0.28), by - 4, int(w * 0.44), 3, 1, hi)
    cv.fill_round_rect(x + int(w * 0.30), y + h - 4, int(w * 0.40), 3, 1, dark)


def draw_clouds(cv, dt, n, pal, bg):
    for i, c in enumerate(CLOUDS):
        c["x"] += c["speed"] * dt / 1000.0
        if c["x"] > SCR_W + 80:
            c["x"] -= SCR_W + 300
        if i >= n:
            continue
        if c["far"]:
            back = tuple(mix(v, bg, 0.42) for v in pal)
            cloud_blob(cv, c["x"], c["y"], c["w"], c["h"], back)
        else:
            if i & 1:
                body, base, hi, dark = pal
                near = (mix(body, hi, 0.30), mix(base, hi, 0.18), hi, dark)
            else:
                near = pal
            cloud_blob(cv, c["x"], c["y"], c["w"], c["h"], near)


def draw_sun(cv, h):
    p = max(0.0, min(1.0, (h - 6.3) / 12.4))
    x = int(28 + p * (SCR_W - 56))
    y = int(74 - 24 * math.sin(p * math.pi))
    core = c565(255, 246, 196)
    at = sky_at(y)
    for i in range(4, 0, -1):
        cv.fill_circle(x, y, 9 + i * 4, mix(core, at, i / 5.0))
    cv.fill_circle(x, y, 11, core)


def draw_moon(cv, phase):
    cx, cy, r = 178, 62, 13
    term = r * math.cos(2 * math.pi * phase)
    waxing = phase < 0.5
    lit = c565(244, 246, 220)
    at = sky_at(cy)
    for i in range(4, 0, -1):
        cv.fill_circle(cx, cy, r + i * 3, mix(lit, at, i / 5.0))
    for dy in range(-r, r + 1):
        dx = int(math.sqrt(r * r - dy * dy))
        for x in range(-dx, dx + 1):
            on = (x >= int(term)) if waxing else (x <= int(-term))
            if not on:
                continue
            d = math.hypot(x, dy) / r
            cv.pixel(cx + x, cy + dy, mix(lit, at, 0.28) if d > 0.86 else lit)


def plate_fill(cv, x, y, w, h, r, alpha):
    for row in range(h):
        inset = 0
        if r > 0 and row < r:
            dy = r - row - 0.5
            inset = int(round(r - math.sqrt(max(0.0, r * r - dy * dy))))
        elif r > 0 and row >= h - r:
            dy = row - (h - r) + 0.5
            inset = int(round(r - math.sqrt(max(0.0, r * r - dy * dy))))
        c = mix(sky_at(y + row), C_BAND, alpha)
        cv.fill_hline(x + inset, y + row, w - 2 * inset, c)
        if row == 0 or row == h - 1:
            cv.fill_hline(x + inset, y + row, w - 2 * inset, mix(c, C_TEXT, 0.16))


def plate_color(y, alpha):
    return mix(sky_at(y), C_BAND, alpha)


def draw_sky(cv, st, frame_now=16000):
    kind = st["weather"]
    night = st["night"]
    overcast = kind in ("cloudy", "rain", "storm", "snow", "fog")
    for y in range(SKY_H):
        cv.fill_hline(0, y, SCR_W, sky_at(y))
    if overcast:
        grey = c565(126, 136, 152)
        for y in range(SKY_H):
            cv.fill_hline(0, y, SCR_W, mix(sky_at(y), grey, 0.07))
    if night and not overcast:
        for i in range(36):
            x = (i * 71) % SCR_W
            y = (i * 37) % (SKY_H - 24)
            v = 110 + 60 * (0.5 + 0.5 * math.sin(i))
            cv.fill_circle(x, y, 0.5 + (i % 3) * 0.2, c565(int(v), int(v), int(v * 0.92)))
    pal = cloud_pal(kind, night)
    if not night:
        if kind in ("clear", "partly"):
            draw_sun(cv, st.get("hour", 12.0))
    elif kind not in ("rain", "storm"):
        draw_moon(cv, 0.247)

    bg_mid = sky_at(56)
    n_clouds = {"clear": 2, "partly": 6, "cloudy": CLOUD_MAX, "rain": CLOUD_MAX,
                "storm": CLOUD_MAX, "snow": CLOUD_MAX - 2, "fog": CLOUD_MAX - 2}.get(kind, 4)
    draw_clouds(cv, 0, n_clouds, pal, bg_mid)

    if kind in ("rain", "storm"):
        n = 34 if kind == "rain" else 46
        for i in range(n):
            x = (i * 53) % (SCR_W + 10) - 5
            y = (i * 29) % SKY_H
            cv.draw_line(x, y, x - 1.5, y + 6 + (i % 6), c565(168, 206, 244))
    if kind == "snow":
        for i in range(42):
            x = (i * 41) % SCR_W
            y = (i * 23) % SKY_H
            cv.fill_circle(x, y, 0.5 + (i % 3) * 0.35, c565(244, 250, 255))
    if kind == "fog":
        for i in range(4):
            y = 42 + i * 13
            x = ((frame_now // (26 + i * 12)) % (SCR_W + 130)) - 65
            c = mix(c565(250, 252, 255), sky_at(y), 0.55)
            cv.fill_round_rect(x, y, 120, 7, 3, c)
            cv.fill_round_rect(x + 55, y + 9, 90, 5, 2, mix(c, sky_at(y), 0.25))

    # ---- translucent text plates ----
    a_top, a_bot = 0.74, 0.78
    plate_fill(cv, *PLATE_TL, 10, a_top)
    plate_fill(cv, *PLATE_TR, 10, a_top)
    plate_fill(cv, *PLATE_B, 12, a_bot)

    text_draw(cv, "f10", 12, 6, st["date"], C_DIM, plate_color(13, a_top))
    text_draw(cv, "f22", 12, 14, st["time"], C_TEXT, plate_color(26, a_top))

    px_, py_, pw, ph = PLATE_TR
    text_draw(cv, "f10", px_ + pw - 10 - tw("f10", st["pod"]), 6, st["pod"], C_DIM, plate_color(13, a_top))
    temp = "%.1f\u00b0" % st["temp"]
    text_draw(cv, "f22", px_ + pw - 10 - tw("f22", temp), 14, temp, C_TEXT, plate_color(26, a_top))

    bx, by_, bw, bh = PLATE_B
    text_draw(cv, "f12", 12, by_ + 2, st["cond"], C_ACCENT if kind == "clear" else (C_COLD if kind in ("rain", "storm") else C_DIM), plate_color(by_ + 9, a_bot))
    hum = "Влажн. %d%%" % st["hum"]
    text_draw(cv, "f10", SCR_W - 14 - tw("f10", hum), by_ + 3, hum, C_DIM, plate_color(by_ + 10, a_bot))
    indoor = "В доме %.1f\u00b0" % st["room"]
    text_draw(cv, "f10", 12, by_ + 17, indoor, C_WHITE, plate_color(by_ + 24, a_bot))


# ------------------------------- icons -------------------------------------
def icon_flame(cv, cx, cy, s, col):
    cv.fill_triangle((cx, cy - s // 2), (cx - s // 2, cy + s // 4), (cx + s // 2, cy + s // 4), col)
    cv.fill_circle(cx, cy + s // 4, s // 3, col)


def icon_cloud(cv, cx, cy, s, col):
    cv.fill_circle(cx - s // 4, cy, s // 3, col)
    cv.fill_circle(cx + s // 5, cy - s // 6, s // 3, col)
    cv.fill_round_rect(cx - s // 2, cy, s, s // 3, s // 6, col)


def icon_bolt(cv, cx, cy, s, col):
    cv.fill_triangle((cx + 2, cy - s // 2), (cx - 4, cy + 2), (cx + 1, cy), col)
    cv.fill_triangle((cx - 1, cy - 1), (cx + 5, cy + s // 2), (cx + 1, cy + 1), col)


def cond_icon(cv, cx, cy, s, kind, night, col, bg):
    r = s // 2
    if kind == "clear":
        if night:
            cv.fill_circle(cx, cy, r, col)
            cv.fill_circle(cx + r // 2, cy - r // 2, r, bg)
        else:
            cv.fill_circle(cx, cy, r - 1, col)
    elif kind == "partly":
        cv.fill_circle(cx - r // 3, cy - r // 2, r - 2, C_ACCENT)
        cv.fill_circle(cx + r // 4, cy + r // 4, r // 2 + 1, col)
        cv.fill_round_rect(cx - r, cy + r // 4, s - 1, r // 2, r // 4, col)
    elif kind == "rain":
        cv.fill_circle(cx, cy - r // 4, r - 2, col)
        cv.fill_rect(cx - r + 1, cy - r // 4, s - 2, r // 2, col)
        cv.draw_line(cx - r // 2, cy + r // 2, cx - r // 2 - 1, cy + r, C_COLD)
        cv.draw_line(cx + r // 2, cy + r // 2, cx + r // 2 - 1, cy + r, C_COLD)
    elif kind == "storm":
        cv.fill_circle(cx, cy - r // 4, r - 2, col)
        cv.fill_rect(cx - r + 1, cy - r // 4, s - 2, r // 2, col)
        icon_bolt(cv, cx, cy + r // 2 + 1, 9, C_ACCENT)
    elif kind == "snow":
        cv.fill_circle(cx, cy - r // 3, r - 2, col)
        cv.fill_rect(cx - r + 1, cy - r // 3, s - 2, r // 2, col)
        cv.fill_circle(cx - r // 2, cy + r // 2 + 1, 1, C_TEXT)
        cv.fill_circle(cx, cy + r + 1, 1, C_TEXT)
        cv.fill_circle(cx + r // 2, cy + r // 2 + 1, 1, C_TEXT)
    elif kind == "fog":
        cv.fill_hline(cx - r, cy - r // 3, s, col)
        cv.fill_hline(cx - r + 2, cy + 1, s - 2, col)
        cv.fill_hline(cx - r, cy + r // 2, s - 3, col)
    else:
        cv.fill_circle(cx - r // 3, cy, r // 2, col)
        cv.fill_circle(cx + r // 3, cy, r // 2, col)
        cv.fill_round_rect(cx - r, cy, s, r // 2, r // 4, col)


# ------------------------------- screens -----------------------------------
def draw_nav(cv, screen):
    cv.fill_rect(0, NAV_Y, SCR_W, SCR_H - NAV_Y, C_PANEL)
    cv.fill_hline(0, NAV_Y, SCR_W, mix(C_PANEL, C_SUB, 0.3))
    labels = ["Дом", "Тепло", "Погода", "Настройки"]
    cxs = [27, 87, 147, 207]
    active = 3 if screen == "calib" else ["home", "heat", "weather", "settings"].index(screen)
    for i, lab in enumerate(labels):
        on = i == active
        col = C_TEXT if on else mix(C_PANEL, C_SUB, 0.85)
        w = tw("f12", lab)
        text_draw(cv, "f12", cxs[i] - w // 2, NAV_Y + 10, lab, col, C_PANEL)
        if on:
            cv.fill_round_rect(cxs[i] - w // 2, NAV_Y + 26, w, 3, 1, C_COLD)


FORECAST = [
    ("Ср 16.12", "cloudy", "-1\u00b0", "-2\u00b0", "82%"),
    ("Чт 17.12", "rain", "+4\u00b0", "-1\u00b0", "100%"),
    ("Пт 18.12", "cloudy", "+4\u00b0", "+0\u00b0", "70%"),
    ("Сб 19.12", "cloudy", "+1\u00b0", "-1\u00b0", "38%"),
    ("Вс 20.12", "cloudy", "+1\u00b0", "+1\u00b0", "26%"),
    ("Пн 21.12", "cloudy", "+1\u00b0", "+1\u00b0", "30%"),
]
COND_SHORT = {"clear": "Ясно", "partly": "Перем.", "cloudy": "Облачно",
              "rain": "Дождь", "storm": "Гроза", "snow": "Снег", "fog": "Туман"}


def draw_home(cv, st):
    draw_sky(cv, st)
    cv.fill_rect(0, SKY_H, SCR_W, NAV_Y - SKY_H, C_PANEL)
    text_draw(cv, "f12", 12, SKY_H + 4, "Прогноз на неделю", C_SUB, C_PANEL)
    for i, (date, kind, hi, lo, p) in enumerate(FORECAST):
        ry = ROW0 + i * ROW_H
        cv.fill_round_rect(6, ry, SCR_W - 12, ROW_H - 1, 6, C_CARD)
        text_draw(cv, "f10", 12, ry + 2, date, C_TEXT, C_CARD)
        cond_icon(cv, 60, ry + 9, 14, kind, False, C_ACCENT if kind == "clear" else (C_COLD if kind in ("rain", "storm") else C_DIM), C_CARD)
        text_draw(cv, "f10", 72, ry + 2, COND_SHORT[kind], C_DIM, C_CARD)
        text_draw(cv, "f10", 172 - tw("f10", p), ry + 2, p, C_COLD, C_CARD)
        hiW, loW = tw("f10", hi), tw("f10", lo)
        text_draw(cv, "f10", SCR_W - 12 - loW, ry + 2, lo, C_SUB, C_CARD)
        text_draw(cv, "f10", SCR_W - 12 - loW - 5 - hiW, ry + 2, hi, C_ACCENT if "+" in hi else C_COLD, C_CARD)
    draw_nav(cv, "home")


def draw_big_btn(cv, x, y, w, h, glyph, enabled, accent):
    bg = mix(C_CARD, C_TEXT, 0.10) if enabled else mix(C_CARD, C_TEXT, 0.03)
    ring = (C_ACCENT if accent else mix(bg, C_TEXT, 0.38)) if enabled else mix(bg, C_SUB, 0.30)
    cv.fill_round_rect(x, y, w, h, 12, bg)
    cv.draw_round_rect(x, y, w, h, 12, ring)
    fg = (C_ACCENT if accent else C_TEXT) if enabled else mix(bg, C_SUB, 0.55)
    text_centered(cv, "f22", x + w // 2, y + h // 2, glyph, fg, bg)


def draw_heat_card(cv, y, day, value, plus_enabled):
    cv.fill_round_rect(6, y, SCR_W - 12, HEAT_H, 12, C_CARD)
    cv.fill_round_rect(6, y + 8, 4, HEAT_H - 16, 2, C_ACCENT if day else C_COLD)
    text_draw(cv, "f12", 18, y + 4, "День" if day else "Ночь", C_SUB, C_CARD)
    text_draw(cv, "f22", 18, y + 18, "%.1f\u00b0" % value, C_TEXT, C_CARD)
    text_draw(cv, "f10", 18, y + 42, "ниже 30°" if day else "макс. +22°", C_SUB, C_CARD)
    draw_big_btn(cv, 108, y + 7, 54, 44, "-", True, False)
    draw_big_btn(cv, 170, y + 7, 54, 44, "+", plus_enabled, True)


def draw_heat(cv, st):
    draw_sky(cv, st)
    cv.fill_rect(0, SKY_H, SCR_W, NAV_Y - SKY_H, C_PANEL)
    cv.fill_round_rect(6, HEAT_TITLE_Y, SCR_W - 12, 26, 8, C_CARD)
    icon_flame(cv, 20, HEAT_TITLE_Y + 13, 13, C_ACCENT)
    text_draw(cv, "f12", 32, HEAT_TITLE_Y + 3, "Отопление", C_TEXT, C_CARD)
    pill_bg = mix(C_CARD, C_GOOD, 0.22)
    cv.fill_round_rect(170, HEAT_TITLE_Y + 4, 58, 18, 6, pill_bg)
    text_centered(cv, "f10", 199, HEAT_TITLE_Y + 13, "Тепло", C_GOOD, pill_bg)
    draw_heat_card(cv, HEAT_Y1, True, 22.0, True)
    draw_heat_card(cv, HEAT_Y2, False, 22.0, False)
    draw_nav(cv, "heat")


def draw_weather(cv, st):
    draw_sky(cv, st)
    cv.fill_rect(0, SKY_H, SCR_W, NAV_Y - SKY_H, C_PANEL)
    text_draw(cv, "f12", 12, SKY_H + 4, "Погода сейчас", C_SUB, C_PANEL)
    text_draw(cv, "f10", SCR_W - 12 - tw("f10", "HA ok"), SKY_H + 7, "HA ok", C_GOOD, C_PANEL)
    rows = [("Улица", "-2.3 C", C_COLD), ("Влажность, %", "90", C_COLD),
            ("В доме", "22.6 C", C_WARM), ("CO2, ppm", "769", C_WARN),
            ("Воздух", "3", C_WARN), ("Давление, мм", "760", C_TEXT)]
    ry = 138
    for k, v, col in rows:
        cv.fill_round_rect(6, ry, SCR_W - 12, 24, 7, C_CARD)
        text_draw(cv, "f10", 14, ry + 6, k, C_SUB, C_CARD)
        text_draw(cv, "f16", SCR_W - 14 - tw("f16", v), ry + 2, v, col, C_CARD)
        ry += 24
    draw_nav(cv, "weather")


def draw_settings(cv, st):
    draw_sky(cv, st)
    cv.fill_rect(0, SKY_H, SCR_W, NAV_Y - SKY_H, C_PANEL)
    text_draw(cv, "f12", 12, SKY_H + 4, "Настройки", C_SUB, C_PANEL)
    lb = "свет 36%"
    text_draw(cv, "f10", SCR_W - 12 - tw("f10", lb), SKY_H + 7, lb, C_SUB, C_PANEL)
    rows = [("Wi-Fi", "room_6"), ("IP", "192.168.1.50"), ("HA", "192.168.1.10"),
            ("Связь", "ok  -58 dBm")]
    ry = ROW0 - 6
    for k, v in rows:
        text_draw(cv, "f10", 14, ry + 3, k, C_SUB, C_PANEL)
        text_draw(cv, "f12", SCR_W - 14 - tw("f12", v), ry + 1, v, C_TEXT, C_PANEL)
        ry += 17

    # brightness row
    cv.fill_round_rect(6, 214, SCR_W - 12, 32, 8, C_CARD)
    text_draw(cv, "f12", 14, 220, "Яркость", C_TEXT, C_CARD)
    for bx in (126, 196):
        bg = mix(C_CARD, C_TEXT, 0.10)
        cv.fill_round_rect(bx, 217, 34, 26, 7, bg)
        cv.draw_round_rect(bx, 217, 34, 26, 7, mix(bg, C_TEXT, 0.34))
        text_centered(cv, "f16", bx + 17, 230, "-" if bx == 126 else "+", C_TEXT, bg)
    text_centered(cv, "f12", 178, 230, "100%", C_TEXT, C_CARD)

    # calibration entry
    cv.fill_round_rect(6, 250, SCR_W - 12, 32, 8, C_CARD2)
    text_draw(cv, "f12", 14, 256, "Калибровка сенсора", C_TEXT, C_CARD2)
    text_draw(cv, "f10", SCR_W - 14 - tw("f10", "свой"), 259, "свой", C_GOOD, C_CARD2)
    draw_nav(cv, "settings")


def draw_calib(cv, st):
    draw_sky(cv, st)
    cv.fill_rect(0, SKY_H, SCR_W, SCR_H - SKY_H, C_PANEL)
    cv.fill_round_rect(6, 138, SCR_W - 12, 92, 12, C_CARD)
    text_draw(cv, "f12", 16, 146, "Калибровка сенсора", C_TEXT, C_CARD)
    text_draw(cv, "f10", 16, 168, "Коснитесь 4 меток", C_SUB, C_CARD)
    text_draw(cv, "f10", 16, 182, "в углах экрана", C_SUB, C_CARD)
    text_draw(cv, "f10", 16, 200, "по одному разу", C_SUB, C_CARD)
    text_draw(cv, "f10", 16, 214, "и держите палец", C_SUB, C_CARD)
    cv.fill_round_rect(6, 236, 108, 44, 10, C_CARD2)
    text_centered(cv, "f16", 60, 258, "Начать", C_TEXT, C_CARD2)
    cv.fill_round_rect(126, 236, 108, 44, 10, C_CARD)
    text_centered(cv, "f16", 180, 258, "Отмена", C_SUB, C_CARD)
    cv.fill_rect(0, NAV_Y, SCR_W, SCR_H - NAV_Y, C_PANEL)
    draw_nav(cv, "calib")


def main():
    os.makedirs(OUT, exist_ok=True)
    global THEME
    shots = []

    variants = [
        ("home_cloudy_night", dict(weather="cloudy", night=True, cond="Облачно", pod="Вечер",
                                   time="21:03", temp=-2.3, hour=21.05), draw_home),
        ("home_cloudy_day", dict(weather="cloudy", night=False, cond="Облачно", pod="День",
                                 time="13:20", temp=-1.8, hour=13.33), draw_home),
        ("home_clear_day", dict(weather="clear", night=False, cond="Ясно", pod="День",
                                time="12:10", temp=-4.1, hour=12.17), draw_home),
        ("home_snow_night", dict(weather="snow", night=True, cond="Снег", pod="Ночь",
                                 time="02:15", temp=-9.6, hour=2.25), draw_home),
        ("home_rain_day", dict(weather="rain", night=False, cond="Дождь", pod="Утро",
                               time="09:40", temp=3.2, hour=9.67), draw_home),
        ("heat", dict(weather="cloudy", night=True, cond="Облачно", pod="Вечер",
                      time="21:04", temp=-2.3), draw_heat),
        ("weather", dict(weather="cloudy", night=True, cond="Облачно", pod="Вечер",
                         time="21:05", temp=-2.3), draw_weather),
        ("settings", dict(weather="cloudy", night=True, cond="Облачно", pod="Вечер",
                          time="21:06", temp=-2.3), draw_settings),
        ("calib", dict(weather="cloudy", night=True, cond="Облачно", pod="Вечер",
                       time="21:07", temp=-2.3), draw_calib),
    ]

    for name, over, fn in variants:
        st = dict(STATE)
        st.update(over)
        THEME = compute_theme(st["weather"], st["night"])
        cv = Canvas(SCR_W, SCR_H)
        fn(cv, st)
        path = os.path.join(OUT, name + ".png")
        cv.img.save(path)
        shots.append((name, cv.img))
        print("saved", path)

    # contact sheet at 2x
    scale = 2
    cols = 3
    rows = (len(shots) + cols - 1) // cols
    pad = 8
    cw, ch = SCR_W * scale + pad, SCR_H * scale + pad
    sheet = Image.new("RGB", (cols * cw + pad, rows * ch + pad), (18, 22, 30))
    for i, (name, img) in enumerate(shots):
        big = img.resize((SCR_W * scale, SCR_H * scale), Image.NEAREST)
        x = pad + (i % cols) * cw
        y = pad + (i // cols) * ch
        sheet.paste(big, (x, y))
    sheet_path = os.path.join(OUT, "sheet.png")
    sheet.save(sheet_path)
    print("saved", sheet_path)


if __name__ == "__main__":
    main()
