#pragma once

// ---------------------------------------------------------------------------
// Copy this file to src/config.h and fill in your own values.
// src/config.h is git-ignored, so credentials never end up in the repository.
// ---------------------------------------------------------------------------

// ============================ Wi-Fi ============================
#define WIFI_SSID      "your-ssid"
#define WIFI_PASSWORD  "your-password"

// ========================= Home Assistant =====================
#define HA_PORT        8123
#define HA_USE_HTTPS   0

// Tried in order; mDNS names work too. Put your host first for a fast boot.
static const char *HA_HOST_CANDIDATES[] = {
    "homeassistant.local",
    "192.168.1.50",
};

// HA -> Profile -> Security -> Create long-lived token.
#define HA_TOKEN "paste-long-lived-token-here"

// ============================ Entities ========================
// Anything this firmware does not need can be left as an empty string.
#define HA_WEATHER        "weather.forecast_home"

#define HA_TARGET_DAY     "input_number.target_temp_day"
#define HA_TARGET_NIGHT   "input_number.target_temp_night"

#define HA_ROOM_TEMP      "sensor.room_temperature"
#define HA_HUMIDITY       "sensor.room_humidity"
#define HA_CO2            "sensor.co2"
#define HA_AQI            "sensor.aqi"
#define HA_PRESSURE       ""

#define HA_CLIMATE        "climate.thermostat"

// ======================= Day / night profile ===================
#define DAY_START_HOUR    7
#define NIGHT_START_HOUR  23

#define TEMP_MIN        16.0f
#define TEMP_MAX        30.0f
#define TEMP_NIGHT_MAX  22.0f   // Night setpoint is hard-capped at +22 C
#define TEMP_STEP       0.5f

// ============================ Timing ==========================
#define TZ_OFFSET_SECONDS 10800      // Moscow = UTC+3
#define HA_POLL_INTERVAL_MS 60000
#define HA_HTTP_TIMEOUT_MS  2500
#define SETPOINT_DEBOUNCE_MS 900

// Daily forecast list on the home tab.
#define HA_FORECAST_TYPE       "daily"
#define HA_FORECAST_DAYS       7
#define HA_FORECAST_INTERVAL_MS 600000UL   // refresh every 10 min

// ===================== On-board LDR + RGB LED ===================
// The CYD has a photoresistor on GPIO34 and a status RGB LED. Depending on the
// board revision the LED is either a discrete 3-pin LED (mode 2) or a single
// WS2812 (mode 1). Set USE_RGB_LED 0 if your board has none.
#define LDR_PIN          34
#define LDR_INVERT       0        // set 1 if a bright room lowers the reading
#define USE_AUTO_BRIGHT  1        // PWM the backlight (GPIO27) from the LDR
#define BL_PWM_CHANNEL   0

#define USE_RGB_LED      1
#define RGB_MODE         2        // 0 = off, 1 = WS2812, 2 = 3-pin PWM
#define RGB_LED_PIN      4        // data pin, mode 1 only
#define RGB_PIN_R        4        // swap these three if the colours are wrong
#define RGB_PIN_G        16
#define RGB_PIN_B        17
#define RGB_INVERT       1        // this revision is common-anode: 1 (0 = common-cathode)
#define RGB_LED_LEVEL    30       // % of full brightness for the status LED
#define RGB_LED_SCAN     0        // 1 = boot-time "which pin is which" test
