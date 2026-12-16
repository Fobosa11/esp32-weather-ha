#include <Arduino.h>
#include <SPI.h>
#include <TFT_eSPI.h>
#include <Preferences.h>
#include <time.h>
#include <math.h>

#include "config.h"
#include "home_assistant.h"
#include "ambient.h"
#include "text.h"

// ============================== hardware =============================
TFT_eSPI tft;
TFT_eSprite sky(&tft);
HomeAssistant ha;
Ambient amb;

// ============================== layout ===============================
#define SCR_W      240
#define SCR_H      320
#define SKY_H      128
#define NAV_Y      286
#define NAV_H      (SCR_H - NAV_Y)

#define ROW0       152
#define ROW_H      19

#define HEAT_TITLE_Y 130
#define HEAT_Y1    160
#define HEAT_Y2    226
#define HEAT_H     58

#define BRIGHT_Y   214
#define BRIGHT_H   32
#define CALBTN_Y   250
#define CALBTN_H   32

// transparent-looking plates inside the hero
#define PLATE_TL_X  4
#define PLATE_TL_Y  3
#define PLATE_TL_W  88
#define PLATE_TL_H  36
#define PLATE_TR_X  148
#define PLATE_TR_W  88
#define PLATE_B_X   4
#define PLATE_B_Y   94
#define PLATE_B_W   232
#define PLATE_B_H   32

// ============================== palette ==============================
const uint16_t C_PANEL  = 0x0884;   // #0B1220
const uint16_t C_CARD   = 0x10E5;   // #141C2E
const uint16_t C_CARD2  = 0x1948;   // #1E2A42
const uint16_t C_TEXT   = 0xEF9F;   // #E9F1FF
const uint16_t C_SUB    = 0xA633;   // #A6BCD8
const uint16_t C_ACCENT = 0xFDC9;   // #FFBA4A
const uint16_t C_WARM   = 0xFB4B;   // #FF6B5A
const uint16_t C_COLD   = 0x7DBF;   // #7FB4FF
const uint16_t C_GOOD   = 0x6F14;   // #6FE3A2
const uint16_t C_WARN   = 0xFE6A;   // #FFCC55
const uint16_t C_BAND   = 0x08A3;   // scrim base inside the sky
const uint16_t C_DIM    = 0xA6F1;   // #A8BAD2

// ============================== state ================================
enum Screen { SC_HOME = 0, SC_HEAT = 1, SC_WEATHER = 2, SC_SETTINGS = 3, SC_CALIB = 4 };
Screen screen = SC_HOME;
bool screenDirty = true;
float shownDay = 22.0f, shownNight = 22.0f;
unsigned long lastSky = 0, lastTouch = 0, lastLocalEdit = 0, touchReady = 0;
bool calibSaved = false;
uint32_t frameCount = 0;
unsigned long lastStat = 0;

struct SkyTheme {
  uint16_t top, bottom;
  bool night;
};
SkyTheme theme;

// ============================== helpers =============================
static uint16_t mix565(uint16_t a, uint16_t b, float t) {
  if (t <= 0) return a;
  if (t >= 1) return b;
  int ar = ((a >> 11) & 0x1F) << 3, ag = ((a >> 5) & 0x3F) << 2, ab = (a & 0x1F) << 3;
  int br = ((b >> 11) & 0x1F) << 3, bg = ((b >> 5) & 0x3F) << 2, bb = (b & 0x1F) << 3;
  return tft.color565(ar + (br - ar) * t, ag + (bg - ag) * t, ab + (bb - ab) * t);
}

static uint16_t skyAt(int y) {
  if (y < 0) y = 0;
  if (y > SKY_H - 1) y = SKY_H - 1;
  return mix565(theme.top, theme.bottom, (float)y / SKY_H);
}

static bool readLocal(struct tm &ti) { return getLocalTime(&ti, 0); }

static float hourNow() {
  struct tm ti;
  if (readLocal(ti)) return ti.tm_hour + ti.tm_min / 60.0f;
  return 12.0f;
}

static String hhmm() {
  struct tm ti;
  if (!readLocal(ti)) return "--:--";
  char b[8];
  snprintf(b, sizeof(b), "%02d:%02d", ti.tm_hour, ti.tm_min);
  return String(b);
}

static String dateRu() {
  static const char *wd[] = {"Вс", "Пн", "Вт", "Ср", "Чт", "Пт", "Сб"};
  struct tm ti;
  if (!readLocal(ti)) return "";
  char b[32];
  snprintf(b, sizeof(b), "%s %d.%02d", wd[ti.tm_wday], ti.tm_mday, ti.tm_mon + 1);
  return String(b);
}

static const char *partOfDay() {
  float h = hourNow();
  if (h < 6.0f) return "Ночь";
  if (h < 12.0f) return "Утро";
  if (h < 18.0f) return "День";
  if (h < 23.0f) return "Вечер";
  return "Ночь";
}

static bool isDayProfile() {
  float h = hourNow();
  if (DAY_START_HOUR < NIGHT_START_HOUR) return h >= DAY_START_HOUR && h < NIGHT_START_HOUR;
  return !(h >= NIGHT_START_HOUR && h < DAY_START_HOUR);
}

static String fmt1(float v) {
  if (isnan(v)) return "--";
  return String(v, 1);
}

static String fmt0(float v, const char *suffix = "") {
  if (isnan(v)) return "--";
  return String((int)roundf(v)) + suffix;
}

static String tempShort(float v) {
  if (isnan(v)) return String("--");
  char b[10];
  snprintf(b, sizeof(b), "%+d", (int)roundf(v));
  return String(b) + "\u00b0";
}

static const char *condText(WeatherKind w) {
  switch (w) {
    case WEATHER_CLEAR:  return "Ясно";
    case WEATHER_PARTLY: return "Перем. облачность";
    case WEATHER_CLOUDY: return "Облачно";
    case WEATHER_RAIN:   return "Дождь";
    case WEATHER_STORM:  return "Гроза";
    case WEATHER_SNOW:   return "Снег";
    case WEATHER_FOG:    return "Туман";
    default:             return "--";
  }
}

static const char *condShort(WeatherKind w) {
  switch (w) {
    case WEATHER_CLEAR:  return "Ясно";
    case WEATHER_PARTLY: return "Перем.";
    case WEATHER_CLOUDY: return "Облачно";
    case WEATHER_RAIN:   return "Дождь";
    case WEATHER_STORM:  return "Гроза";
    case WEATHER_SNOW:   return "Снег";
    case WEATHER_FOG:    return "Туман";
    default:             return "--";
  }
}

static bool inRect(int x, int y, int rx, int ry, int rw, int rh) {
  return x >= rx && x < rx + rw && y >= ry && y < ry + rh;
}

// ============================== theme ===============================
static void computeTheme(float h, WeatherKind w) {
  uint16_t nTop = tft.color565(8, 12, 34), nBot = tft.color565(26, 34, 72);
  uint16_t dTop = tft.color565(30, 110, 194), dBot = tft.color565(150, 204, 236);
  uint16_t rTop = tft.color565(88, 56, 106), rBot = tft.color565(244, 156, 96);
  uint16_t sTop = tft.color565(48, 38, 90), sBot = tft.color565(230, 106, 74);

  float t;
  if (h < 5.0f)       { theme.top = nTop; theme.bottom = nBot; }
  else if (h < 6.8f)  { t = (h - 5.0f) / 1.8f;  theme.top = mix565(nTop, rTop, t); theme.bottom = mix565(nBot, rBot, t); }
  else if (h < 17.2f) { t = (h - 6.8f) / 10.4f; theme.top = mix565(rTop, dTop, t); theme.bottom = mix565(rBot, dBot, t); }
  else if (h < 19.4f) { t = (h - 17.2f) / 2.2f; theme.top = mix565(dTop, sTop, t); theme.bottom = mix565(dBot, sBot, t); }
  else                { t = (h - 19.4f) / 4.6f; theme.top = mix565(sTop, nTop, t); theme.bottom = mix565(sBot, nBot, t); }

  theme.night = (h < 6.3f || h >= 19.4f);
  bool night = theme.night;

  // Overcast conditions get their own moody grey-blue sky.
  uint16_t tTop = 0, tBot = 0;
  float k = 0.85f;
  switch (w) {
    case WEATHER_CLOUDY:
      tTop = night ? tft.color565(36, 44, 62) : tft.color565(74, 88, 108);
      tBot = night ? tft.color565(62, 72, 96) : tft.color565(132, 146, 164);
      break;
    case WEATHER_RAIN:
      tTop = night ? tft.color565(26, 34, 50) : tft.color565(54, 66, 86);
      tBot = night ? tft.color565(48, 58, 80) : tft.color565(104, 118, 140);
      break;
    case WEATHER_STORM:
      tTop = night ? tft.color565(20, 26, 40) : tft.color565(42, 50, 70);
      tBot = night ? tft.color565(38, 46, 68) : tft.color565(88, 98, 122);
      break;
    case WEATHER_SNOW:
      tTop = night ? tft.color565(42, 50, 68) : tft.color565(88, 100, 120);
      tBot = night ? tft.color565(68, 78, 102) : tft.color565(146, 158, 176);
      break;
    case WEATHER_FOG:
      tTop = night ? tft.color565(46, 52, 64) : tft.color565(96, 106, 120);
      tBot = night ? tft.color565(72, 80, 96) : tft.color565(152, 162, 176);
      break;
    default:
      k = 0.0f;
      break;
  }
  if (k > 0.0f) {
    theme.top = mix565(theme.top, tTop, k);
    theme.bottom = mix565(theme.bottom, tBot, k);
  }
}

// ============================== particles ===========================
#define CLOUD_MAX 14
struct Drop { float x, y, len, speed; };
struct Flake { float x, y, r, speed; };
struct Star { float x, y, r, phase; };
struct CloudP { float x, y, w, h, speed; bool far; };
struct CloudPal { uint16_t body, base, hi, dark; };

Drop rain[46];
Flake snow[42];
Star stars[36];
CloudP clouds[CLOUD_MAX];

static void initParticles() {
  for (auto &d : rain)  d = {(float)random(SCR_W), (float)random(SKY_H), (float)random(6, 12), (float)random(90, 170) / 10.0f};
  for (auto &f : snow)  f = {(float)random(SCR_W), (float)random(SKY_H), (float)random(7, 19) / 10.0f, (float)random(14, 34) / 10.0f};
  for (auto &s : stars) s = {(float)random(SCR_W), (float)random(SKY_H - 24), (float)random(5, 12) / 10.0f, (float)random(0, 628) / 100.0f};
}

static void initClouds() {
  for (int i = 0; i < CLOUD_MAX; i++) {
    bool far = (i < 6);
    clouds[i].far = far;
    clouds[i].x = -230.0f + i * 38.0f + random(-10, 10);
    clouds[i].y = far ? (32.0f + random(-3, 3)) : (50.0f + random(-4, 8));
    clouds[i].w = far ? (78.0f + random(0, 42)) : (108.0f + random(0, 62));
    clouds[i].h = far ? (17.0f + random(0, 5)) : (23.0f + random(0, 9));
    clouds[i].speed = far ? (1.6f + random(0, 18) / 10.0f) : (3.0f + random(0, 30) / 10.0f);
  }
}

// ============================== sky drawing =========================
static void drawGradient() {
  for (int y = 0; y < SKY_H; y++) sky.drawFastHLine(0, y, SCR_W, skyAt(y));
}

static void veil(float amount) {
  uint16_t grey = sky.color565(126, 136, 152);
  for (int y = 0; y < SKY_H; y++) sky.drawFastHLine(0, y, SCR_W, mix565(skyAt(y), grey, amount));
}

static void drawStars(unsigned long now) {
  if (!theme.night) return;
  for (auto &s : stars) {
    float k = 0.5f + 0.5f * sin(now / 640.0f + s.phase);
    uint8_t v = (uint8_t)(110 + 130 * k);
    sky.fillCircle(s.x, s.y, s.r, sky.color565(v, v, (uint8_t)(v * 0.92f)));
  }
}

static void drawSun(float h) {
  float p = constrain((h - 6.3f) / 12.4f, 0.0f, 1.0f);
  int x = 28 + (int)(p * (SCR_W - 56));
  int y = 74 - (int)(24 * sinf(p * PI));
  uint16_t core = tft.color565(255, 246, 196);
  uint16_t at = skyAt(y);
  for (int i = 4; i >= 1; i--) sky.fillCircle(x, y, 9 + i * 4, mix565(core, at, i / 5.0f));
  sky.fillCircle(x, y, 11, core);
}

// 0 = new moon, 0.25 = first quarter, 0.5 = full, 0.75 = last quarter.
static float moonPhase() {
  time_t t = time(nullptr);
  if (t < 100000) return 0.5f;
  const double syn = 29.530588853 * 86400.0;
  double p = fmod((double)t - 947182440.0, syn);
  if (p < 0) p += syn;
  return (float)(p / syn);
}

static void drawMoon() {
  const int cx = 178, cy = 62, r = 13;
  float phase = moonPhase();
  float term = r * cosf(2.0f * PI * phase);
  bool waxing = phase < 0.5f;
  uint16_t lit = tft.color565(246, 248, 222);
  uint16_t at = skyAt(cy);

  for (int i = 4; i >= 1; i--) sky.fillCircle(cx, cy, r + i * 3, mix565(lit, at, i / 5.0f));

  for (int dy = -r; dy <= r; dy++) {
    int dx = (int)sqrtf((float)(r * r - dy * dy));
    for (int x = -dx; x <= dx; x++) {
      bool on = waxing ? (x >= (int)term) : (x <= (int)-term);
      if (!on) continue;
      float d = sqrtf((float)(x * x + dy * dy)) / r;
      uint16_t c = d > 0.86f ? mix565(lit, at, 0.30f) : lit;
      sky.drawPixel(cx + x, cy + dy, c);
    }
  }
}

static void cloudBlob(float x, float y, float w, float h, const CloudPal &p) {
  int xi = (int)x, yi = (int)y, wi = (int)w, hi = (int)h;
  if (wi < 16) wi = 16;
  if (hi < 14) hi = 14;
  int r = hi / 2;
  int baseY = yi + hi - r;

  sky.fillCircle(xi + (int)(wi * 0.18f), baseY, r, p.body);
  sky.fillCircle(xi + (int)(wi * 0.42f), baseY - 3, r + 3, p.hi);
  sky.fillCircle(xi + (int)(wi * 0.66f), baseY - 1, r + 1, p.body);
  sky.fillCircle(xi + (int)(wi * 0.86f), baseY, r - 1, p.body);
  sky.fillRoundRect(xi + 2, baseY, wi - 4, r + 1, r / 2, p.body);
  // bright top rim + a soft shadow under the middle give the cloud volume
  sky.fillRoundRect(xi + (int)(wi * 0.28f), baseY - 4, (int)(wi * 0.44f), 3, 1, p.hi);
  sky.fillRoundRect(xi + (int)(wi * 0.30f), yi + hi - 4, (int)(wi * 0.40f), 3, 1, p.dark);
}

static void drawClouds(unsigned long dt, int n, const CloudPal &p, uint16_t bg) {
  for (int i = 0; i < CLOUD_MAX; i++) {
    CloudP &c = clouds[i];
    c.x += c.speed * dt / 1000.0f;
    if (c.x > SCR_W + 80) c.x -= (SCR_W + 300);
    if (i >= n) continue;
    if (c.far) {
      // push the back layer towards the sky colour for depth
      CloudPal back = {mix565(p.body, bg, 0.42f), mix565(p.base, bg, 0.42f),
                       mix565(p.hi, bg, 0.42f), mix565(p.dark, bg, 0.42f)};
      cloudBlob(c.x, c.y, c.w, c.h, back);
    } else {
      // patchy tone variation so a solid deck still reads as many clouds
      CloudPal nearPal = (i & 1) ? CloudPal{mix565(p.body, p.hi, 0.30f), mix565(p.base, p.hi, 0.18f),
                                           p.hi, p.dark}
                                : p;
      cloudBlob(c.x, c.y, c.w, c.h, nearPal);
    }
  }
}

static CloudPal cloudPal(WeatherKind w, bool night) {
  CloudPal p;
  if (night) {
    switch (w) {
      case WEATHER_CLEAR:  p = {tft.color565(64, 72, 92), tft.color565(46, 52, 70), tft.color565(86, 96, 118), tft.color565(36, 42, 56)}; break;
      case WEATHER_PARTLY: p = {tft.color565(66, 74, 94), tft.color565(48, 54, 72), tft.color565(88, 98, 120), tft.color565(38, 44, 58)}; break;
      case WEATHER_RAIN:   p = {tft.color565(58, 66, 86), tft.color565(42, 48, 66), tft.color565(78, 88, 108), tft.color565(30, 36, 50)}; break;
      case WEATHER_STORM:  p = {tft.color565(48, 54, 72), tft.color565(34, 40, 56), tft.color565(64, 72, 92), tft.color565(24, 28, 40)}; break;
      case WEATHER_SNOW:   p = {tft.color565(96, 106, 126), tft.color565(72, 80, 100), tft.color565(120, 130, 150), tft.color565(56, 64, 84)}; break;
      case WEATHER_FOG:    p = {tft.color565(86, 92, 104), tft.color565(66, 72, 84), tft.color565(106, 112, 124), tft.color565(52, 58, 70)}; break;
      default:             p = {tft.color565(72, 82, 102), tft.color565(54, 62, 80), tft.color565(94, 104, 126), tft.color565(40, 46, 60)}; break;
    }
  } else {
    switch (w) {
      case WEATHER_CLEAR:  p = {tft.color565(238, 244, 252), tft.color565(198, 212, 232), tft.color565(252, 253, 255), tft.color565(176, 192, 216)}; break;
      case WEATHER_PARTLY: p = {tft.color565(228, 236, 248), tft.color565(186, 200, 220), tft.color565(246, 250, 255), tft.color565(164, 180, 204)}; break;
      case WEATHER_RAIN:   p = {tft.color565(146, 154, 172), tft.color565(112, 120, 138), tft.color565(168, 176, 192), tft.color565(96, 104, 122)}; break;
      case WEATHER_STORM:  p = {tft.color565(120, 126, 146), tft.color565(90, 96, 116), tft.color565(142, 148, 166), tft.color565(76, 82, 102)}; break;
      case WEATHER_SNOW:   p = {tft.color565(198, 206, 220), tft.color565(166, 176, 194), tft.color565(216, 222, 232), tft.color565(146, 156, 176)}; break;
      case WEATHER_FOG:    p = {tft.color565(188, 194, 204), tft.color565(162, 170, 182), tft.color565(206, 212, 220), tft.color565(148, 156, 168)}; break;
      default:             p = {tft.color565(176, 184, 200), tft.color565(140, 150, 168), tft.color565(196, 204, 218), tft.color565(120, 130, 148)}; break;
    }
  }
  return p;
}

static void drawRainFx(unsigned long dt, int n) {
  uint16_t col = sky.color565(172, 208, 244);
  for (int i = 0; i < n; i++) {
    Drop &d = rain[i];
    d.y += d.speed * dt / 16.0f;
    d.x -= d.speed * dt / 44.0f;
    if (d.y > SKY_H + 8) { d.y = -14; d.x = random(SCR_W + 40); }
    if (d.x < -6) d.x = SCR_W + 6;
    sky.drawLine((int)d.x, (int)d.y, (int)(d.x - 1.5f), (int)(d.y + d.len), col);
  }
}

static void drawSnowFx(unsigned long dt, unsigned long now) {
  for (int i = 0; i < 42; i++) {
    snow[i].y += snow[i].speed * dt / 90.0f;
    snow[i].x += sinf(now / 900.0f + i * 0.7f) * 0.4f;
    if (snow[i].y > SKY_H) { snow[i].y = -5; snow[i].x = random(SCR_W); }
    sky.fillCircle(snow[i].x, snow[i].y, snow[i].r, tft.color565(244, 250, 255));
  }
}

static void drawStormFx(unsigned long now) {
  unsigned long p = now % 2600;
  bool flash = (p < 70) || (p > 120 && p < 190);
  if (!flash) return;
  sky.fillRect(0, 0, SCR_W, SKY_H, tft.color565(158, 170, 202));
  int bx = 118;
  sky.fillTriangle(bx, 30, bx - 22, 76, bx + 2, 72, tft.color565(255, 249, 176));
  sky.fillTriangle(bx + 8, 68, bx - 12, 114, bx + 10, 106, tft.color565(255, 255, 224));
}

static void drawFogFx(unsigned long now) {
  for (int i = 0; i < 4; i++) {
    int y = 40 + i * 13;
    int x = (int)((now / (26 + i * 12)) % (SCR_W + 130)) - 65;
    uint16_t c = mix565(tft.color565(250, 252, 255), skyAt(y), 0.55f);
    sky.fillRoundRect(x, y, 120, 7, 3, c);
    sky.fillRoundRect(x + 55, y + 9, 90, 5, 2, mix565(c, skyAt(y), 0.25f));
  }
}

// ==================== translucent plates inside the hero ============
// Filled with a blend of the local sky colour so the animation stays visible
// behind them, instead of an opaque bar.
static void plateFill(int x, int y, int w, int h, int r, float alpha) {
  for (int row = 0; row < h; row++) {
    int inset = 0;
    if (r > 0 && row < r) {
      float dy = r - row - 0.5f;
      inset = r - (int)sqrtf((float)(r * r) - dy * dy);
    } else if (r > 0 && row >= h - r) {
      float dy = row - (h - r) + 0.5f;
      inset = r - (int)sqrtf((float)(r * r) - dy * dy);
    }
    uint16_t c = mix565(skyAt(y + row), C_BAND, alpha);
    sky.drawFastHLine(x + inset, y + row, w - 2 * inset, c);
    // 1px light edge so the plate still reads as a panel
    if (row == 0 || row == h - 1) {
      sky.drawFastHLine(x + inset, y + row, w - 2 * inset, mix565(c, C_TEXT, 0.16f));
    }
  }
}

static uint16_t plateColor(int y, float alpha) { return mix565(skyAt(y), C_BAND, alpha); }

static void drawPlates() {
  const float aTop = 0.58f, aBot = 0.62f;

  plateFill(PLATE_TL_X, PLATE_TL_Y, PLATE_TL_W, PLATE_TL_H, 10, aTop);
  plateFill(PLATE_TR_X, PLATE_TL_Y, PLATE_TR_W, PLATE_TL_H, 10, aTop);
  plateFill(PLATE_B_X, PLATE_B_Y, PLATE_B_W, PLATE_B_H, 12, aBot);

  // top-left: date over clock
  textDraw(sky, f10, 12, 6, dateRu(), C_DIM, plateColor(13, aTop));
  textDraw(sky, f22, 12, 14, hhmm(), C_TEXT, plateColor(26, aTop));

  // top-right: part of day over outdoor temperature
  String pod = partOfDay();
  textDraw(sky, f10, PLATE_TR_X + PLATE_TR_W - 10 - textWidth(f10, pod), 6, pod, C_DIM, plateColor(13, aTop));
  String temp = fmt1(ha.state.outsideTemp) + "\u00b0";
  textDraw(sky, f22, PLATE_TR_X + PLATE_TR_W - 10 - textWidth(f22, temp), 14, temp, C_TEXT, plateColor(26, aTop));

  // bottom plate: condition + humidity, then indoor temperature
  textDraw(sky, f12, 12, PLATE_B_Y + 2, condText(ha.state.weather), C_TEXT, plateColor(PLATE_B_Y + 9, aBot));

  String hum;
  if (!isnan(ha.state.humidity)) hum = String("Влажн. ") + String((int)roundf(ha.state.humidity)) + "%";
  if (hum.length()) {
    textDraw(sky, f10, SCR_W - 14 - textWidth(f10, hum), PLATE_B_Y + 3, hum, C_DIM,
             plateColor(PLATE_B_Y + 10, aBot));
  }
  String in = "В доме " + fmt1(ha.state.roomTemp) + "\u00b0";
  textDraw(sky, f10, 12, PLATE_B_Y + 17, in, C_TEXT, plateColor(PLATE_B_Y + 24, aBot));
}

static void drawSky(unsigned long dt, unsigned long now) {
  float h = hourNow();
  WeatherKind w = ha.state.weather;
  computeTheme(h, w);

  drawGradient();

  bool overcast = (w == WEATHER_CLOUDY || w == WEATHER_RAIN || w == WEATHER_STORM ||
                   w == WEATHER_SNOW || w == WEATHER_FOG);
  if (overcast) veil(0.18f);

  // stars stay in the sky for every night condition; overcast simply hides them
  if (theme.night) drawStars(now);

  CloudPal pal = cloudPal(w, theme.night);
  uint16_t bgMid = skyAt(56);

  if (!theme.night) {
    if (w == WEATHER_CLEAR || w == WEATHER_PARTLY || w == WEATHER_UNKNOWN) drawSun(h);
  } else if (w != WEATHER_RAIN && w != WEATHER_STORM) {
    drawMoon();
  }

  switch (w) {
    case WEATHER_CLEAR:  drawClouds(dt, 2, pal, bgMid); break;
    case WEATHER_PARTLY: drawClouds(dt, 6, pal, bgMid); break;
    case WEATHER_CLOUDY: drawClouds(dt, CLOUD_MAX, pal, bgMid); break;
    case WEATHER_RAIN:   drawClouds(dt, CLOUD_MAX, pal, bgMid); drawRainFx(dt, 34); break;
    case WEATHER_STORM:  drawClouds(dt, CLOUD_MAX, pal, bgMid); drawRainFx(dt, 46);
                         drawStormFx(now); break;
    case WEATHER_SNOW:   drawClouds(dt, CLOUD_MAX - 2, pal, bgMid); drawSnowFx(dt, now); break;
    case WEATHER_FOG:    drawClouds(dt, CLOUD_MAX - 2, pal, bgMid); drawFogFx(now); break;
    default:             drawClouds(dt, 4, pal, bgMid); break;
  }

  drawPlates();
  sky.pushSprite(0, 0);
}

// ============================== vector icons ========================
static void iconFlame(int cx, int cy, int s, uint16_t col) {
  tft.fillTriangle(cx, cy - s / 2, cx - s / 2, cy + s / 4, cx + s / 2, cy + s / 4, col);
  tft.fillCircle(cx, cy + s / 4, s / 3, col);
}

static void iconDrop(int cx, int cy, int s, uint16_t col) {
  tft.fillTriangle(cx, cy - s / 2, cx - s / 3, cy + s / 6, cx + s / 3, cy + s / 6, col);
  tft.fillCircle(cx, cy + s / 6, s / 3, col);
}

static void iconCo2(int cx, int cy, int s, uint16_t col) {
  int r = s / 4;
  tft.fillCircle(cx - r, cy + r, r, col);
  tft.fillCircle(cx + r, cy + r, r, col);
  tft.fillCircle(cx, cy - r, r, col);
}

static void iconShield(int cx, int cy, int s, uint16_t col) {
  tft.fillTriangle(cx - s / 2, cy - s / 3, cx + s / 2, cy - s / 3, cx, cy + s / 2, col);
  tft.fillRect(cx - s / 2, cy - s / 2, s, s / 4, col);
}

static void iconHome(int cx, int cy, int s, uint16_t col) {
  tft.fillTriangle(cx, cy - s / 2, cx - s / 2, cy, cx + s / 2, cy, col);
  tft.fillRect(cx - s / 2 + 2, cy, s - 4, s / 2, col);
}

static void iconGear(int cx, int cy, int s, uint16_t col) {
  tft.drawCircle(cx, cy, s / 2 - 2, col);
  for (int i = 0; i < 8; i++) {
    float a = i * PI / 4;
    tft.drawLine(cx + cosf(a) * (s / 2 - 2), cy + sinf(a) * (s / 2 - 2),
                 cx + cosf(a) * (s / 2 + 1), cy + sinf(a) * (s / 2 + 1), col);
  }
  tft.fillCircle(cx, cy, 1, col);
}

static void iconBolt(int cx, int cy, int s, uint16_t col) {
  tft.fillTriangle(cx + 2, cy - s / 2, cx - 4, cy + 2, cx + 1, cy, col);
  tft.fillTriangle(cx - 1, cy - 1, cx + 5, cy + s / 2, cx + 1, cy + 1, col);
}

static void drawCondIcon(int cx, int cy, int s, WeatherKind w, bool night, uint16_t col, uint16_t bg) {
  int r = s / 2;
  switch (w) {
    case WEATHER_CLEAR:
      if (night) {
        tft.fillCircle(cx, cy, r, col);
        tft.fillCircle(cx + r / 2, cy - r / 2, r, bg);
      } else {
        tft.fillCircle(cx, cy, r - 1, col);
      }
      break;
    case WEATHER_PARTLY:
      tft.fillCircle(cx - r / 3, cy - r / 2, r - 2, C_ACCENT);
      tft.fillCircle(cx + r / 4, cy + r / 4, r / 2 + 1, col);
      tft.fillRoundRect(cx - r, cy + r / 4, s - 1, r / 2, r / 4, col);
      break;
    case WEATHER_RAIN:
      tft.fillCircle(cx, cy - r / 4, r - 2, col);
      tft.fillRect(cx - r + 1, cy - r / 4, s - 2, r / 2, col);
      tft.drawLine(cx - r / 2, cy + r / 2, cx - r / 2 - 1, cy + r, C_COLD);
      tft.drawLine(cx + r / 2, cy + r / 2, cx + r / 2 - 1, cy + r, C_COLD);
      break;
    case WEATHER_STORM:
      tft.fillCircle(cx, cy - r / 4, r - 2, col);
      tft.fillRect(cx - r + 1, cy - r / 4, s - 2, r / 2, col);
      iconBolt(cx, cy + r / 2 + 1, 9, C_ACCENT);
      break;
    case WEATHER_SNOW:
      tft.fillCircle(cx, cy - r / 3, r - 2, col);
      tft.fillRect(cx - r + 1, cy - r / 3, s - 2, r / 2, col);
      tft.fillCircle(cx - r / 2, cy + r / 2 + 1, 1, C_TEXT);
      tft.fillCircle(cx, cy + r + 1, 1, C_TEXT);
      tft.fillCircle(cx + r / 2, cy + r / 2 + 1, 1, C_TEXT);
      break;
    case WEATHER_FOG:
      tft.drawFastHLine(cx - r, cy - r / 3, s, col);
      tft.drawFastHLine(cx - r + 2, cy + 1, s - 2, col);
      tft.drawFastHLine(cx - r, cy + r / 2, s - 3, col);
      break;
    default:
      tft.fillCircle(cx - r / 3, cy, r / 2, col);
      tft.fillCircle(cx + r / 3, cy, r / 2, col);
      tft.fillRoundRect(cx - r, cy, s, r / 2, r / 4, col);
      break;
  }
}

// ============================== navigation ==========================
static void drawNav() {
  tft.fillRect(0, NAV_Y, SCR_W, NAV_H, C_PANEL);
  tft.drawFastHLine(0, NAV_Y, SCR_W, mix565(C_PANEL, C_SUB, 0.3f));

  const char *labels[4] = {"Дом", "Тепло", "Погода", "Настройки"};
  const int cx[4] = {27, 87, 147, 207};

  int active = (screen == SC_CALIB) ? 3 : (int)screen;
  for (int i = 0; i < 4; i++) {
    bool on = (i == active);
    uint16_t col = on ? C_TEXT : mix565(C_PANEL, C_SUB, 0.85f);
    int w = textWidth(f12, labels[i]);
    textDraw(tft, f12, cx[i] - w / 2, NAV_Y + 10, labels[i], col, C_PANEL);
    if (on) {
      tft.fillRoundRect(cx[i] - w / 2, NAV_Y + 26, w, 3, 1, C_COLD);
    }
  }
}

// ============================== home ================================
static void drawHome() {
  tft.fillRect(0, SKY_H, SCR_W, NAV_Y - SKY_H, C_PANEL);

  textDraw(tft, f12, 12, SKY_H + 4, "Прогноз на неделю", C_SUB, C_PANEL);

  const HaState &s = ha.state;
  if (!s.forecastValid || s.forecastDays == 0) {
    const char *msg = s.online ? "Загрузка прогноза..." : "Нет данных HA";
    textDraw(tft, f10, 12, SKY_H + 26, msg, C_SUB, C_PANEL);
  }

  static const char *wd[7] = {"Вс", "Пн", "Вт", "Ср", "Чт", "Пт", "Сб"};
  for (int i = 0; i < HA_FORECAST_DAYS; i++) {
    if (i >= (int)s.forecastDays) continue;
    int ry = ROW0 + i * ROW_H;
    tft.fillRoundRect(6, ry, SCR_W - 12, ROW_H - 1, 6, C_CARD);
    const ForecastDay &d = s.forecast[i];

    char dbuf[16];
    snprintf(dbuf, sizeof(dbuf), "%s %d.%02d", wd[d.wday & 7], d.mday, d.mon);
    textDraw(tft, f10, 12, ry + 2, dbuf, C_TEXT, C_CARD);

    drawCondIcon(60, ry + 9, 14, d.weather, false, C_COLD, C_CARD);

    textDraw(tft, f10, 72, ry + 2, condShort(d.weather), C_SUB, C_CARD);

    if (!isnan(d.precip) && d.precip >= 1.0f) {
      String p = String((int)roundf(d.precip)) + "%";
      textDraw(tft, f10, 172 - textWidth(f10, p), ry + 2, p, C_COLD, C_CARD);
    }

    String temps = tempShort(d.tmax) + " " + tempShort(d.tmin);
    textDraw(tft, f10, SCR_W - 12 - textWidth(f10, temps), ry + 2, temps, C_TEXT, C_CARD);
  }

  drawNav();
  screenDirty = false;
}

// ============================== heating =============================
static void drawBigBtn(int x, int y, int w, int h, const char *glyph, bool enabled, bool accent) {
  uint16_t bg = enabled ? mix565(C_CARD, C_TEXT, 0.10f) : mix565(C_CARD, C_TEXT, 0.03f);
  uint16_t ring = enabled ? (accent ? C_ACCENT : mix565(bg, C_TEXT, 0.38f))
                          : mix565(bg, C_SUB, 0.30f);
  tft.fillRoundRect(x, y, w, h, 12, bg);
  tft.drawRoundRect(x, y, w, h, 12, ring);
  uint16_t fg = enabled ? (accent ? C_ACCENT : C_TEXT) : mix565(bg, C_SUB, 0.55f);
  textDrawCentered(tft, f22, x + w / 2, y + h / 2, glyph, fg, bg);
}

static void drawHeatCard(int y, bool day, float value, bool plusEnabled) {
  tft.fillRoundRect(6, y, SCR_W - 12, HEAT_H, 12, C_CARD);
  tft.fillRoundRect(6, y + 8, 4, HEAT_H - 16, 2, day ? C_ACCENT : C_COLD);

  textDraw(tft, f12, 18, y + 4, day ? "День" : "Ночь", C_SUB, C_CARD);
  textDraw(tft, f22, 18, y + 18, fmt1(value) + "\u00b0", C_TEXT, C_CARD);
  textDraw(tft, f10, 18, y + 42, day ? "ниже 30°" : "макс. +22°", C_SUB, C_CARD);

  drawBigBtn(108, y + 7, 54, 44, "-", true, false);
  drawBigBtn(170, y + 7, 54, 44, "+", plusEnabled, true);
}

static void drawHeatScreen() {
  tft.fillRect(0, SKY_H, SCR_W, NAV_Y - SKY_H, C_PANEL);

  bool on = ha.state.climateOn;
  tft.fillRoundRect(6, HEAT_TITLE_Y, SCR_W - 12, 26, 8, C_CARD);
  iconFlame(20, HEAT_TITLE_Y + 13, 13, on ? C_ACCENT : C_SUB);
  textDraw(tft, f12, 32, HEAT_TITLE_Y + 3, "Отопление", C_TEXT, C_CARD);

  uint16_t pill = on ? mix565(C_CARD, C_GOOD, 0.22f) : mix565(C_CARD, C_TEXT, 0.10f);
  tft.fillRoundRect(170, HEAT_TITLE_Y + 4, 58, 18, 6, pill);
  textDrawCentered(tft, f10, 199, HEAT_TITLE_Y + 13, on ? "Тепло" : "Выкл", on ? C_GOOD : C_SUB, pill);

  bool nightPlus = shownNight < TEMP_NIGHT_MAX - 0.001f;
  drawHeatCard(HEAT_Y1, true, shownDay, true);
  drawHeatCard(HEAT_Y2, false, shownNight, nightPlus);

  drawNav();
  screenDirty = false;
}

// ============================== weather =============================
static uint16_t levelColor(float v, float good, float warn) {
  if (isnan(v)) return C_SUB;
  if (v <= good) return C_GOOD;
  if (v <= warn) return C_WARN;
  return C_WARM;
}

static void drawWeatherScreen() {
  tft.fillRect(0, SKY_H, SCR_W, NAV_Y - SKY_H, C_PANEL);

  const HaState &s = ha.state;
  textDraw(tft, f12, 12, SKY_H + 4, "Погода сейчас", C_SUB, C_PANEL);

  String st = s.online ? String("HA ok") : String("нет связи");
  textDraw(tft, f10, SCR_W - 12 - textWidth(f10, st), SKY_H + 7, st, s.online ? C_GOOD : C_WARM, C_PANEL);

  float mm = s.pressure * 0.750062f;
  struct Row { const char *k; String v; uint16_t c; };
  Row rows[6] = {
      {"Улица", fmt1(s.outsideTemp) + " C", C_COLD},
      {"Влажность, %", fmt0(s.humidity), C_COLD},
      {"В доме", fmt1(s.roomTemp) + " C", C_WARM},
      {"CO2, ppm", fmt0(s.co2), levelColor(s.co2, 800, 1200)},
      {"Воздух", fmt0(s.aqi), levelColor(s.aqi, 1, 3)},
      {"Давление, мм", isnan(s.pressure) ? String("--") : String((int)roundf(mm)), C_TEXT},
  };

  int ry = 150;
  for (int i = 0; i < 6; i++) {
    tft.fillRoundRect(6, ry, SCR_W - 12, 22, 6, C_CARD);
    textDraw(tft, f10, 14, ry + 6, rows[i].k, C_SUB, C_CARD);
    int w = textWidth(f16, rows[i].v);
    textDraw(tft, f16, SCR_W - 14 - w, ry + 1, rows[i].v, rows[i].c, C_CARD);
    ry += 22;
  }

  drawNav();
  screenDirty = false;
}

// ============================== settings ============================
// small ± button used by the brightness row
static void drawMiniBtn(int x, int y, int w, int h, const char *glyph) {
  uint16_t bg = mix565(C_CARD, C_TEXT, 0.10f);
  tft.fillRoundRect(x, y, w, h, 7, bg);
  tft.drawRoundRect(x, y, w, h, 7, mix565(bg, C_TEXT, 0.34f));
  textDrawCentered(tft, f16, x + w / 2, y + h / 2, glyph, C_TEXT, bg);
}

// Brightness ceiling picked in Settings, kept across reboots.
static const char *UI_NS = "cyd_ui";

static uint8_t loadBrightness() {
  Preferences p;
  if (!p.begin(UI_NS, false)) return 100;
  uint8_t v = p.getUChar("bright", 100);
  p.end();
  return v;
}

static void saveBrightness(uint8_t v) {
  Preferences p;
  if (!p.begin(UI_NS, false)) return;
  p.putUChar("bright", v);
  p.end();
}

// Status colour for the on-board WS2812: red = HA lost, amber = heating,
// faint blue = quiet night, dim white = normal.
static void updateLed(unsigned long now) {
  float k = 0.5f + 0.5f * sinf(now / 1500.0f);
  // RGB_LED_LEVEL (30) -> peak channel ~76, dimmed at night
  float ceil = RGB_LED_LEVEL * 2.55f * (theme.night ? 0.55f : 1.0f);
  uint8_t r = 0, g = 0, b = 0;
  if (!ha.state.online) {
    // hard, fast blink: unmistakably "no link", not the warm heating colour
    r = (uint8_t)(ceil * ((now % 900) < 320 ? 1.0f : 0.10f));
  } else if (ha.state.climateOn) {
    // warm orange: red dominant, a touch of green, blue fully off
    r = (uint8_t)(ceil * (0.90f + 0.10f * k));
    g = (uint8_t)(r * 0.28f);
  } else if (theme.night) {
    // quiet night: blue with a hint of red so it stays warm, not cold white
    r = (uint8_t)(ceil * 0.07f);
    g = (uint8_t)(ceil * 0.03f);
    b = (uint8_t)(ceil * 0.42f * (0.65f + 0.35f * k));
  } else {
    // daylight idle: soft warm white, deliberately all three channels
    r = (uint8_t)(ceil * 0.26f);
    g = (uint8_t)(ceil * 0.16f);
    b = (uint8_t)(ceil * 0.10f);
  }
  amb.setLed(r, g, b);
}

static void drawSettingsScreen() {
  tft.fillRect(0, SKY_H, SCR_W, NAV_Y - SKY_H, C_PANEL);

  textDraw(tft, f12, 12, SKY_H + 4, "Настройки", C_SUB, C_PANEL);

  char lb[20];
  snprintf(lb, sizeof(lb), "свет %d%%", amb.level());
  textDraw(tft, f10, SCR_W - 12 - textWidth(f10, lb), SKY_H + 7, lb, C_SUB, C_PANEL);

  String ip = WiFi.isConnected() ? WiFi.localIP().toString() : String("-");
  int rssi = WiFi.isConnected() ? WiFi.RSSI() : 0;

  String link = (ha.state.online ? "ok" : "нет");
  link += "  " + String(rssi) + " dBm";

  struct Row { const char *k; String v; };
  Row rows[] = {
      {"Wi-Fi", String(WIFI_SSID)},
      {"IP", ip},
      {"HA", ha.state.host.length() ? ha.state.host : String("-")},
      {"Связь", link},
  };

  int ry = ROW0 - 6;
  for (auto &r : rows) {
    textDraw(tft, f10, 14, ry + 3, r.k, C_SUB, C_PANEL);
    String v = r.v;
    while (textWidth(f12, v) > 128 && v.length() > 3) v.remove(v.length() - 1);
    textDraw(tft, f12, SCR_W - 14 - textWidth(f12, v), ry + 1, v, C_TEXT, C_PANEL);
    ry += 17;
  }

  // ---- brightness (saved in NVS, LDR still dims it at night) ----
  tft.fillRoundRect(6, BRIGHT_Y, SCR_W - 12, BRIGHT_H, 8, C_CARD);
  textDraw(tft, f12, 14, BRIGHT_Y + 6, "Яркость", C_TEXT, C_CARD);
  drawMiniBtn(126, BRIGHT_Y + 3, 34, 26, "-");
  drawMiniBtn(196, BRIGHT_Y + 3, 34, 26, "+");
  char vb[8];
  snprintf(vb, sizeof(vb), "%d%%", amb.userMax());
  textDrawCentered(tft, f12, 178, BRIGHT_Y + 16, vb, C_TEXT, C_CARD);

  // ---- calibration entry, sensor state on the right ----
  tft.fillRoundRect(6, CALBTN_Y, SCR_W - 12, CALBTN_H, 8, C_CARD2);
  textDraw(tft, f12, 14, CALBTN_Y + 6, "Калибровка сенсора", C_TEXT, C_CARD2);
  const char *touchState = calibSaved ? "свой" : "заводск.";
  textDraw(tft, f10, SCR_W - 14 - textWidth(f10, touchState), CALBTN_Y + 9, touchState,
           calibSaved ? C_GOOD : C_SUB, C_CARD2);

  drawNav();
  screenDirty = false;
}

// step the backlight ceiling, persist it and repaint the row
static void changeBrightness(int delta) {
  int v = amb.userMax() + delta;
  if (v < 20) v = 20;
  if (v > 100) v = 100;
  if (v == amb.userMax()) return;
  amb.setUserMax(v);
  saveBrightness((uint8_t)v);
  screenDirty = true;
}

// ============================== calibration ========================
static const char *TOUCH_NS = "cyd_touch";
static uint16_t calDefault[5] = {269, 3512, 307, 3454, 3};

static bool validCal(const uint16_t *c) {
  if (!c[0] || !c[1] || !c[2] || !c[3]) return false;
  if (c[4] > 7) return false;
  long dx = (long)c[1] - (long)c[0];
  long dy = (long)c[3] - (long)c[2];
  return dx > 500 && dx < 4400 && dy > 500 && dy < 4400;
}

static bool loadTouchCal(uint16_t *out) {
  Preferences p;
  if (!p.begin(TOUCH_NS, false)) return false;
  bool ok = false;
  if (p.isKey("cal")) {
    uint16_t t[5];
    if (p.getBytes("cal", t, sizeof(t)) == sizeof(t) && validCal(t)) {
      memcpy(out, t, sizeof(t));
      ok = true;
    }
  }
  p.end();
  return ok;
}

static void saveTouchCal(const uint16_t *c) {
  Preferences p;
  if (!p.begin(TOUCH_NS, false)) return;
  p.putBytes("cal", c, sizeof(uint16_t) * 5);
  p.end();
}

static void drawCalibScreen() {
  tft.fillRect(0, SKY_H, SCR_W, SCR_H - SKY_H, C_PANEL);

  tft.fillRoundRect(6, 138, SCR_W - 12, 92, 12, C_CARD);
  textDraw(tft, f12, 16, 146, "Калибровка сенсора", C_TEXT, C_CARD);
  textDraw(tft, f10, 16, 168, "Коснитесь 4 меток", C_SUB, C_CARD);
  textDraw(tft, f10, 16, 182, "в углах экрана", C_SUB, C_CARD);
  textDraw(tft, f10, 16, 200, "по одному разу", C_SUB, C_CARD);
  textDraw(tft, f10, 16, 214, "и держите палец", C_SUB, C_CARD);

  tft.fillRoundRect(6, 236, 108, 44, 10, C_CARD2);
  textDrawCentered(tft, f16, 60, 258, "Начать", C_TEXT, C_CARD2);

  tft.fillRoundRect(126, 236, 108, 44, 10, C_CARD);
  textDrawCentered(tft, f16, 180, 258, "Отмена", C_SUB, C_CARD);

  tft.fillRect(0, NAV_Y, SCR_W, NAV_H, C_PANEL);
}

// --- own 4-point routine: clearer than the blocking library helper ---------
static const int CAL_X[4] = {18, 18, SCR_W - 19, SCR_W - 19};
static const int CAL_Y[4] = {18, SCR_H - 19, 18, SCR_H - 19};  // UL, BL, UR, BR

static bool calWaitRelease(unsigned long ms) {
  unsigned long t0 = millis();
  while (millis() - t0 < ms) {
    if (tft.getTouchRawZ() < 220) return true;
    delay(10);
  }
  return false;
}

static bool calReadPoint(int tx, int ty, uint16_t &rx, uint16_t &ry) {
  unsigned long t0 = millis();
  while (millis() - t0 < 25000) {
    if (tft.getTouchRawZ() > 320) break;
    delay(10);
  }
  if (millis() - t0 >= 25000) return false;

  uint32_t sx = 0, sy = 0;
  int n = 0;
  for (int i = 0; i < 12; i++) {
    uint16_t x, y;
    tft.getTouchRaw(&x, &y);
    if (tft.getTouchRawZ() > 250) {
      sx += x;
      sy += y;
      n++;
    }
    delay(12);
  }
  if (n < 4) return false;
  rx = (uint16_t)(sx / n);
  ry = (uint16_t)(sy / n);
  (void)tx;
  (void)ty;
  return true;
}

static void calScreen(int idx) {
  tft.fillScreen(C_PANEL);
  textDraw(tft, f12, 12, 10, "Калибровка сенсора", C_TEXT, C_PANEL);
  char b[24];
  snprintf(b, sizeof(b), "Метка %d из 4", idx + 1);
  textDraw(tft, f12, 12, 30, b, C_ACCENT, C_PANEL);
  textDraw(tft, f10, 12, 52, "Нажмите на кружок", C_SUB, C_PANEL);
  textDraw(tft, f10, 12, 66, "и держите палец", C_SUB, C_PANEL);

  int x = CAL_X[idx], y = CAL_Y[idx];
  tft.fillCircle(x, y, 7, C_ACCENT);
  tft.drawCircle(x, y, 12, C_TEXT);
  tft.drawCircle(x, y, 13, C_ACCENT);
}

static void runCalibration() {
  calWaitRelease(1500);

  uint16_t raw[4][2];
  for (int i = 0; i < 4; i++) {
    calScreen(i);
    if (!calReadPoint(CAL_X[i], CAL_Y[i], raw[i][0], raw[i][1])) {
      tft.fillScreen(C_PANEL);
      textDrawCentered(tft, f12, SCR_W / 2, 150, "Нет нажатия", C_WARM, C_PANEL);
      delay(1400);
      screen = SC_SETTINGS;
      screenDirty = true;
      touchReady = millis() + 500;
      return;
    }
    calWaitRelease(2500);
  }

  // same maths as TFT_eSPI::calibrateTouch, but on our averaged samples
  uint16_t v[8] = {raw[0][0], raw[0][1], raw[1][0], raw[1][1],
                   raw[2][0], raw[2][1], raw[3][0], raw[3][1]};
  bool rotate = false;
  uint16_t x0, x1, y0, y1;
  if (abs((int)v[0] - (int)v[2]) > abs((int)v[1] - (int)v[3])) {
    rotate = true;
    x0 = (v[1] + v[3]) / 2;
    x1 = (v[5] + v[7]) / 2;
    y0 = (v[0] + v[4]) / 2;
    y1 = (v[2] + v[6]) / 2;
  } else {
    x0 = (v[0] + v[2]) / 2;
    x1 = (v[4] + v[6]) / 2;
    y0 = (v[1] + v[5]) / 2;
    y1 = (v[3] + v[7]) / 2;
  }

  bool invX = false, invY = false;
  if (x0 > x1) { uint16_t t = x0; x0 = x1; x1 = t; invX = true; }
  if (y0 > y1) { uint16_t t = y0; y0 = y1; y1 = t; invY = true; }
  x1 = (uint16_t)(x1 - x0);
  y1 = (uint16_t)(y1 - y0);

  uint16_t cal[5] = {x0, x1, y0, y1, (uint16_t)((rotate ? 1 : 0) | (invX ? 2 : 0) | (invY ? 4 : 0))};
  bool ok = validCal(cal);
  Serial.printf("[Touch] cal %u %u %u %u flag=%u valid=%d raw %u/%u %u/%u %u/%u %u/%u\n",
                cal[0], cal[1], cal[2], cal[3], cal[4], ok,
                v[0], v[1], v[2], v[3], v[4], v[5], v[6], v[7]);

  if (ok) {
    tft.setTouch(cal);
    saveTouchCal(cal);
    calibSaved = true;
  } else {
    memcpy(cal, calDefault, sizeof(cal));
    tft.setTouch(cal);
  }

  tft.fillScreen(C_PANEL);
  textDrawCentered(tft, ok ? f16 : f12, SCR_W / 2, 150,
                   ok ? "Калибровка сохранена" : "Не удалось, сброс", ok ? C_GOOD : C_WARM, C_PANEL);
  delay(1200);

  screen = SC_SETTINGS;
  screenDirty = true;
  lastTouch = millis();
  touchReady = millis() + 700;
}

// ============================== touch ===============================
static void handleTouch(unsigned long now) {
  if ((long)(now - touchReady) < 0) return;

  uint16_t tx, ty;
  if (!tft.getTouch(&tx, &ty)) return;
  if (now - lastTouch < 180) return;
  lastTouch = now;

  int x = tx, y = ty;

  if (screen == SC_CALIB) {
    if (inRect(x, y, 6, 236, 108, 44)) { runCalibration(); return; }
    if (inRect(x, y, 126, 236, 108, 44) || y >= NAV_Y) {
      screen = SC_SETTINGS;
      screenDirty = true;
    }
    return;
  }

  if (y >= NAV_Y) {
    Screen next = (x < 58) ? SC_HOME : (x < 118) ? SC_HEAT : (x < 178) ? SC_WEATHER : SC_SETTINGS;
    if (next != screen) {
      screen = next;
      screenDirty = true;
    }
    return;
  }

  if (screen == SC_HEAT) {
    if (y < HEAT_TITLE_Y + 30) {
      ha.setClimate(!ha.state.climateOn);
      screenDirty = true;
      return;
    }
    for (int i = 0; i < 2; i++) {
      int cy = (i == 0) ? HEAT_Y1 : HEAT_Y2;
      bool day = (i == 0);
      if (y < cy || y > cy + HEAT_H) continue;
      bool minus = inRect(x, y, 104, cy + 3, 62, 52);
      bool plus = inRect(x, y, 166, cy + 3, 62, 52);
      if (!minus && !plus) continue;

      float v = day ? shownDay : shownNight;
      float hi = day ? TEMP_MAX : TEMP_NIGHT_MAX;
      v += plus ? TEMP_STEP : -TEMP_STEP;
      if (v > hi) v = hi;
      if (v < TEMP_MIN) v = TEMP_MIN;
      if (fabsf(v - (day ? shownDay : shownNight)) < 0.01f) return;

      if (day) shownDay = v; else shownNight = v;
      ha.setTarget(day, v);
      lastLocalEdit = now;
      screenDirty = true;
      return;
    }
    return;
  }

  if (screen == SC_SETTINGS) {
    if (inRect(x, y, 6, CALBTN_Y, SCR_W - 12, CALBTN_H)) {
      screen = SC_CALIB;
      screenDirty = true;
      return;
    }
    if (inRect(x, y, 120, BRIGHT_Y, 44, BRIGHT_H)) { changeBrightness(-10); return; }
    if (inRect(x, y, 192, BRIGHT_Y, 44, BRIGHT_H)) { changeBrightness(+10); return; }
    return;
  }
}

// ============================== setup / loop ========================
#define LED_SCAN RGB_LED_SCAN   // boot-time finder for the RGB LED pin

#if LED_SCAN && USE_RGB_LED
// Lights one LED channel at a time and names it on screen, so the pin order of
// a discrete RGB LED (or the existence of a WS2812) can be confirmed by eye.
static void ledPinScan() {
  const uint8_t pins[3] = {RGB_PIN_R, RGB_PIN_G, RGB_PIN_B};
  const char *names[3] = {"R", "G", "B"};

  for (int i = 0; i < 3; i++) {
    for (int j = 0; j < 3; j++) {
      pinMode(pins[j], OUTPUT);
      digitalWrite(pins[j], LOW);
    }
    tft.fillScreen(C_PANEL);
    textDraw(tft, f12, 16, 40, "канал", C_SUB, C_PANEL);
    textDraw(tft, f22, 16, 58, names[i], C_TEXT, C_PANEL);
    char b[24];
    snprintf(b, sizeof(b), "GPIO %u", pins[i]);
    textDraw(tft, f12, 16, 100, b, C_SUB, C_PANEL);
    textDraw(tft, f10, 16, 130, "какого цвета горит?", C_SUB, C_PANEL);
    Serial.printf("[LED] %s on GPIO %u\n", names[i], pins[i]);

    digitalWrite(pins[i], HIGH);
    delay(3000);
    digitalWrite(pins[i], LOW);
    delay(300);
  }
  tft.fillScreen(C_PANEL);
}
#endif

void setup() {
  Serial.begin(115200);
  delay(120);
  Serial.println("\n=== CYD: weather + HA climate ===");

  tft.init();
  tft.setRotation(0);
  tft.fillScreen(C_PANEL);

#if LED_SCAN && USE_RGB_LED
  ledPinScan();
#endif

  sky.setColorDepth(16);
  if (!sky.createSprite(SCR_W, SKY_H)) Serial.println("sky sprite alloc failed");

  initParticles();
  initClouds();

  uint16_t cal[5];
  if (loadTouchCal(cal)) {
    calibSaved = true;
    Serial.println("[Touch] calibration loaded from NVS");
  } else {
    memcpy(cal, calDefault, sizeof(cal));
    Serial.println("[Touch] default calibration");
  }
  tft.setTouch(cal);

  Serial.printf("[Mem] free heap after sprite: %u\n", ESP.getFreeHeap());
  amb.begin();
  amb.setUserMax(loadBrightness());
  Serial.printf("[UI] brightness ceiling %d%%\n", amb.userMax());

  ha.begin();
  shownDay = ha.state.targetDay;
  shownNight = ha.state.targetNight;

  computeTheme(hourNow(), ha.state.weather);
  drawSky(0, millis());
  drawHome();
  Serial.printf("[Mem] free heap after first draw: %u\n", ESP.getFreeHeap());
}

void loop() {
  unsigned long now = millis();

  amb.loop(now);
  ha.loop();
  updateLed(now);

  if (now - lastLocalEdit > 3000) {
    if (fabsf(shownDay - ha.state.targetDay) > 0.01f) { shownDay = ha.state.targetDay; screenDirty = true; }
    if (fabsf(shownNight - ha.state.targetNight) > 0.01f) { shownNight = ha.state.targetNight; screenDirty = true; }
  }

  handleTouch(now);

  // animated sky at ~15 fps
  bool animate = (screen != SC_SETTINGS && screen != SC_CALIB);
  if (animate && (now - lastSky >= 66 || lastSky == 0)) {
    unsigned long dt = lastSky ? (now - lastSky) : 66;
    if (dt > 160) dt = 160;
    drawSky(dt, now);
    lastSky = now;
    frameCount++;
  }

  if (now - lastStat > 15000) {
    if (lastStat) {
      Serial.printf("[UI] fps=%.1f heap=%u light=%d%% raw=%d bl=%d%%\n",
                    frameCount * 1000.0f / (now - lastStat), ESP.getFreeHeap(),
                    amb.level(), amb.raw(), amb.brightness());
    }
    frameCount = 0;
    lastStat = now;
  }

  if (screenDirty) {
    switch (screen) {
      case SC_HOME:     drawHome(); break;
      case SC_HEAT:     drawHeatScreen(); break;
      case SC_WEATHER:  drawWeatherScreen(); break;
      case SC_SETTINGS: drawSettingsScreen(); break;
      default:          drawCalibScreen(); break;
    }
  }

  delay(4);
}
