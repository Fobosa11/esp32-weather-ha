#pragma once

#include <Arduino.h>
#include <TFT_eSPI.h>
#include "fonts.h"

// ---------------------------------------------------------------------------
// Minimal UTF-8 text renderer for the 4bpp bitmap fonts in fonts.h.
// Everything is blended against a known background colour, which keeps text
// crisp even though the fonts are anti-aliased.
// ---------------------------------------------------------------------------

static inline uint16_t textBlend(uint16_t bg, uint16_t fg, uint8_t a4) {
  if (a4 == 0) return bg;
  if (a4 >= 15) return fg;
  int br = ((bg >> 11) & 0x1F) << 3, bgc = ((bg >> 5) & 0x3F) << 2, bb = (bg & 0x1F) << 3;
  int fr = ((fg >> 11) & 0x1F) << 3, fgc = ((fg >> 5) & 0x3F) << 2, fb = (fg & 0x1F) << 3;
  int r = br + (fr - br) * a4 / 15;
  int g = bgc + (fgc - bgc) * a4 / 15;
  int b = bb + (fb - bb) * a4 / 15;
  return ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3);
}

static inline const uint8_t *textFindGlyph(const BitmapFont &f, uint16_t cp, int &w, int &h,
                                           int &ox, int &oy, int &adv) {
  uint16_t lo = 0, hi = f.count;
  while (lo < hi) {
    uint16_t mid = (lo + hi) / 2;
    if (f.cp[mid] == cp) {
      w = f.w[mid];
      h = f.h[mid];
      ox = f.ox[mid];
      oy = f.oy[mid];
      adv = f.adv[mid];
      return f.bits + f.off[mid];
    }
    if (f.cp[mid] < cp) lo = mid + 1;
    else hi = mid;
  }
  w = 0; h = 0; ox = 0; oy = 0; adv = 0;
  return nullptr;
}

static inline uint16_t textNextCp(const String &s, size_t &i) {
  uint8_t c = (uint8_t)s[i];
  if (c < 0x80) { i++; return c; }
  if ((c & 0xE0) == 0xC0 && i + 1 < s.length()) {
    uint16_t v = ((c & 0x1F) << 6) | (s[i + 1] & 0x3F);
    i += 2;
    return v;
  }
  if ((c & 0xF0) == 0xE0 && i + 2 < s.length()) {
    uint16_t v = ((c & 0x0F) << 12) | ((s[i + 1] & 0x3F) << 6) | (s[i + 2] & 0x3F);
    i += 3;
    return v;
  }
  i++;
  return '?';
}

static inline int textWidth(const BitmapFont &f, const String &s) {
  int total = 0;
  size_t i = 0;
  while (i < s.length()) {
    uint16_t cp = textNextCp(s, i);
    int w, h, ox, oy, adv;
    textFindGlyph(f, cp, w, h, ox, oy, adv);
    total += adv;
  }
  return total;
}

// y is the top of the line; drawing happens on `dev` (TFT_eSPI or TFT_eSprite).
static inline void textDraw(TFT_eSPI &dev, const BitmapFont &f, int x, int y,
                            const String &s, uint16_t fg, uint16_t bg) {
  int baseline = y + f.ascent;
  int penX = x;
  int maxX = dev.width(), maxY = dev.height();
  size_t i = 0;

  while (i < s.length()) {
    uint16_t cp = textNextCp(s, i);
    int w, h, ox, oy, adv;
    const uint8_t *bits = textFindGlyph(f, cp, w, h, ox, oy, adv);
    if (bits && w > 0 && h > 0) {
      int gx = penX + ox, gy = baseline + oy;
      uint16_t pal[16];
      for (int k = 0; k < 16; k++) pal[k] = textBlend(bg, fg, k);
      for (int row = 0; row < h; row++) {
        int py = gy + row;
        if (py < 0 || py >= maxY) continue;
        for (int col = 0; col < w; col++) {
          int px = gx + col;
          if (px < 0 || px >= maxX) continue;
          int idx = row * w + col;
          uint8_t a = (idx & 1) ? (bits[idx >> 1] & 0x0F) : (bits[idx >> 1] >> 4);
          if (a) dev.drawPixel(px, py, pal[a]);
        }
      }
    }
    penX += adv;
  }
}

static inline void textDrawCentered(TFT_eSPI &dev, const BitmapFont &f, int cx, int cy,
                                    const String &s, uint16_t fg, uint16_t bg) {
  int w = textWidth(f, s);
  textDraw(dev, f, cx - w / 2, cy - (f.ascent / 2) + 1, s, fg, bg);
}
