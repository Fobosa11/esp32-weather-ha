#pragma once

#include <Arduino.h>
#include "config.h"

// ---------------------------------------------------------------------------
// On-board light sensor (LDR), backlight PWM and the single WS2812 RGB LED of
// the ESP32-2432S0xx board.
//
// The LDR drives the backlight so the panel is dim at night and bright in
// daylight; the RGB LED is used as a quiet status light (HA link, heating).
// The WS2812 bit-bang below is cycle-counted, so no extra library is needed.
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
    pinMode(RGB_LED_PIN, OUTPUT);
    digitalWrite(RGB_LED_PIN, LOW);
    delayMicroseconds(60);
#endif
    Serial.printf("[LDR] raw=%d level=%d%%\n", raw_, level_);
  }

  void loop(unsigned long now) {
    if (now - lastSample_ >= 250) {
      lastSample_ = now;
      int raw = analogRead(LDR_PIN);
      raw_ = (raw_ * 3 + raw) / 4;   // smooth so the backlight never flickers
      int lv = toLevel(raw_);
      if (abs(lv - level_) >= 2) level_ = lv;
#if USE_AUTO_BRIGHT
      // never below 45 % so the screen stays readable in a dark room,
      // and full brightness if the sensor looks disconnected
      int pct = raw_ < 20 ? 100 : (45 + level_ * 55 / 100);
      setBrightness((uint8_t)pct);
#endif
    }
    if (now - lastLed_ >= 120) {
      lastLed_ = now;
      if (ledDirty_) {
        ledDirty_ = false;
        sendPixel(ledG_, ledR_, ledB_);
      }
    }
  }

  int raw() const { return raw_; }
  int level() const { return level_; }
  int brightness() const { return bright_; }

  void setLed(uint8_t r, uint8_t g, uint8_t b) {
    if (r == ledR_ && g == ledG_ && b == ledB_) return;
    ledR_ = r;
    ledG_ = g;
    ledB_ = b;
    ledDirty_ = true;
  }

  // Direct frame to any GPIO: used by the boot-time pin finder.
  // ws2812=false simply drives the pin high (discrete LED).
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
      ambWait(14000);   // ~60 us latch between frames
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
  uint8_t ledR_ = 0, ledG_ = 0, ledB_ = 0;
  bool ledDirty_ = false;
  unsigned long lastSample_ = 0, lastLed_ = 0;

  static int toLevel(int raw) {
    int v = LDR_INVERT ? (4095 - raw) : raw;
    if (v < 0) v = 0;
    if (v > 4095) v = 4095;
    return v * 100 / 4095;
  }

#if USE_RGB_LED
  static void sendPixel(uint8_t g, uint8_t r, uint8_t b) {
    noInterrupts();
    for (int rep = 0; rep < 2; rep++) {   // a second frame makes the latch safe
      for (int i = 7; i >= 0; i--) ledBit(RGB_LED_PIN, (g >> i) & 1);
      for (int i = 7; i >= 0; i--) ledBit(RGB_LED_PIN, (r >> i) & 1);
      for (int i = 7; i >= 0; i--) ledBit(RGB_LED_PIN, (b >> i) & 1);
      ambWait(14000);                     // ~58 us latch between frames
    }
    interrupts();
    delayMicroseconds(70);      // >50 us latch
  }
#else
  static void sendPixel(uint8_t, uint8_t, uint8_t) {}
#endif

  // 1 us = 240 cycles at 240 MHz; ambWait() itself costs ~20 cycles, so the
  // requested counts are a little smaller than the nominal pulse widths.
  static inline void ledBit(uint8_t pin, uint8_t v) {
    GPIO.out_w1ts = (1u << pin);
    ambWait(v ? 148 : 64);
    GPIO.out_w1tc = (1u << pin);
    ambWait(v ? 88 : 172);
  }
};
