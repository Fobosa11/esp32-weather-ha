#pragma once

#include <Arduino.h>
#include "config.h"

// ---------------------------------------------------------------------------
// On-board light sensor (LDR), backlight PWM and the status RGB LED.
//
//   * LDR on GPIO34 drives the backlight (GPIO27, LEDC) so the panel is dim at
//     night and bright in daylight.
//   * The status LED is either a discrete 3-pin RGB LED (RGB_MODE 2, PWM per
//     channel) or a WS2812 (RGB_MODE 1, bit-banged from the CPU cycle counter,
//     no extra library needed).
// ---------------------------------------------------------------------------

static inline uint32_t ambCycles() {
  uint32_t c;
  __asm__ __volatile__("rsr %0, ccount" : "=a"(c));
  return c;
}

static inline void ambWait(uint32_t n) {
  uint32_t s = ambCycles();
  while ((ambCycles() - s) < n) {
  }
}

class Ambient {
 public:
  void begin() {
#if USE_AUTO_BRIGHT
    ledcSetup(BL_PWM_CHANNEL, 5000, 8);
    ledcAttachPin(TFT_BL, BL_PWM_CHANNEL);
#endif
    analogReadResolution(12);
    analogSetPinAttenuation(LDR_PIN, ADC_11db);

    long sum = 0;
    for (int i = 0; i < 8; i++) {
      sum += analogRead(LDR_PIN);
      delay(2);
    }
    raw_ = (int)(sum / 8);
    level_ = toLevel(raw_);
    setBrightness(100);

#if USE_RGB_LED
#if RGB_MODE == 2
    ledcSetup(RGB_CH_R, 5000, 8);
    ledcSetup(RGB_CH_G, 5000, 8);
    ledcSetup(RGB_CH_B, 5000, 8);
    ledcAttachPin(RGB_PIN_R, RGB_CH_R);
    ledcAttachPin(RGB_PIN_G, RGB_CH_G);
    ledcAttachPin(RGB_PIN_B, RGB_CH_B);
    applyLed(0, 0, 0);
#elif RGB_MODE == 1
    pinMode(RGB_LED_PIN, OUTPUT);
    digitalWrite(RGB_LED_PIN, LOW);
    delayMicroseconds(60);
#endif
#else
    // Status LED not used: park its pins at the "off" level so it cannot glow.
    const uint8_t off = RGB_INVERT ? HIGH : LOW;
    pinMode(RGB_PIN_R, OUTPUT);
    digitalWrite(RGB_PIN_R, off);
    pinMode(RGB_PIN_G, OUTPUT);
    digitalWrite(RGB_PIN_G, off);
    pinMode(RGB_PIN_B, OUTPUT);
    digitalWrite(RGB_PIN_B, off);
#endif
    Serial.printf("[LDR] raw=%d level=%d%%\n", raw_, level_);
  }

  void loop(unsigned long now) {
    if (now - lastSample_ >= 250) {
      lastSample_ = now;
      int raw = analogRead(LDR_PIN);
      raw_ = (raw_ * 3 + raw) / 4;   // smooth so the backlight never flickers
      if (raw_ > 25) ldrSeen_ = true;   // the sensor can actually see light
      int lv = toLevel(raw_);
      if (abs(lv - level_) >= 2) level_ = lv;
#if USE_AUTO_BRIGHT
      // 62..100 % of the user's ceiling, but only while the LDR has ever seen
      // light. If the case shadows it (raw stays 0), use the ceiling as is, so
      // "100 %" really means full power instead of a hidden 62 %.
      int pct = ldrSeen_ ? (userMax_ * (62 + level_ * 38 / 100) / 100) : userMax_;
      setBrightness((uint8_t)pct);
#endif
    }
#if USE_RGB_LED
    if (ledDirty_ && now - lastLed_ >= 40) {
      lastLed_ = now;
      ledDirty_ = false;
      applyLed(ledR_, ledG_, ledB_);
    }
#endif
  }

  int raw() const { return raw_; }
  int level() const { return level_; }
  int brightness() const { return bright_; }
  int userMax() const { return userMax_; }

  // Upper brightness picked in Settings; the LDR scales below it.
  void setUserMax(int pct) {
    if (pct < 20) pct = 20;
    if (pct > 100) pct = 100;
    userMax_ = pct;
    lastSample_ = 0;   // apply on the next loop()
  }

  void setLed(uint8_t r, uint8_t g, uint8_t b) {
    if (r == ledR_ && g == ledG_ && b == ledB_) return;
    ledR_ = r;
    ledG_ = g;
    ledB_ = b;
    ledDirty_ = true;
  }

  // Drive one pin straight from the test sketch: ws2812=false is a plain HIGH.
  static void probe(uint8_t pin, uint8_t r, uint8_t g, uint8_t b, bool ws2812) {
    if (pin > 31) return;
    pinMode(pin, OUTPUT);
    if (!ws2812) {
      digitalWrite(pin, HIGH);
      return;
    }
    noInterrupts();
    for (int rep = 0; rep < 2; rep++) {
      for (int i = 7; i >= 0; i--) ledBit(pin, (g >> i) & 1);
      for (int i = 7; i >= 0; i--) ledBit(pin, (r >> i) & 1);
      for (int i = 7; i >= 0; i--) ledBit(pin, (b >> i) & 1);
      ambWait(14000);   // ~58 us latch between frames
    }
    interrupts();
  }

  void setBrightness(uint8_t pct) {
    if (pct < 8) pct = 8;
    if (pct > 100) pct = 100;
    if (pct == bright_) return;
    bright_ = pct;
#if USE_AUTO_BRIGHT
    ledcWrite(BL_PWM_CHANNEL, (uint32_t)pct * 255 / 100);
#endif
  }

 private:
  int raw_ = 0;
  int level_ = 0;
  int bright_ = 0;
  int userMax_ = 100;
  bool ldrSeen_ = false;
  uint8_t ledR_ = 0, ledG_ = 0, ledB_ = 0;
  bool ledDirty_ = false;
  unsigned long lastSample_ = 0, lastLed_ = 0;

#if USE_RGB_LED && RGB_MODE == 2
  static const uint8_t RGB_CH_R = 1;
  static const uint8_t RGB_CH_G = 2;
  static const uint8_t RGB_CH_B = 3;

  static uint8_t outLevel(uint8_t v) { return RGB_INVERT ? (uint8_t)(255 - v) : v; }

  static void applyLed(uint8_t r, uint8_t g, uint8_t b) {
    ledcWrite(RGB_CH_R, outLevel(r));
    ledcWrite(RGB_CH_G, outLevel(g));
    ledcWrite(RGB_CH_B, outLevel(b));
  }
#elif USE_RGB_LED && RGB_MODE == 1
  static void applyLed(uint8_t r, uint8_t g, uint8_t b) {
    noInterrupts();
    for (int rep = 0; rep < 2; rep++) {   // a second frame makes the latch safe
      for (int i = 7; i >= 0; i--) ledBit(RGB_LED_PIN, (g >> i) & 1);
      for (int i = 7; i >= 0; i--) ledBit(RGB_LED_PIN, (r >> i) & 1);
      for (int i = 7; i >= 0; i--) ledBit(RGB_LED_PIN, (b >> i) & 1);
      ambWait(14000);
    }
    interrupts();
    delayMicroseconds(70);      // >50 us latch
  }
#else
  static void applyLed(uint8_t, uint8_t, uint8_t) {}
#endif

  static int toLevel(int raw) {
    int v = LDR_INVERT ? (4095 - raw) : raw;
    if (v < 0) v = 0;
    if (v > 4095) v = 4095;
    return v * 100 / 4095;
  }

  // 1 us = 240 cycles at 240 MHz; ambWait() itself costs ~20 cycles, so the
  // requested counts are a little smaller than the nominal pulse widths.
  static inline void ledBit(uint8_t pin, uint8_t v) {
    GPIO.out_w1ts = (1u << pin);
    ambWait(v ? 148 : 64);
    GPIO.out_w1tc = (1u << pin);
    ambWait(v ? 88 : 172);
  }
};
