#pragma once

#include <Arduino.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <ESPmDNS.h>
#include <ArduinoJson.h>
#include <time.h>

#include "config.h"

enum WeatherKind {
  WEATHER_UNKNOWN = 0,
  WEATHER_CLEAR,
  WEATHER_PARTLY,
  WEATHER_CLOUDY,
  WEATHER_RAIN,
  WEATHER_STORM,
  WEATHER_SNOW,
  WEATHER_FOG
};

// One row of the daily forecast list.
struct ForecastDay {
  WeatherKind weather = WEATHER_UNKNOWN;
  int8_t wday = 0;      // 0 = Sunday (tm_wday convention)
  int8_t mday = 1;
  int8_t mon = 1;
  float tmax = NAN;     // daytime high
  float tmin = NAN;     // night low
  float precip = NAN;   // precipitation probability, %
};

// --- civil date <-> day number (no timegm on the ESP32) -------------------
static inline long haDaysFromCivil(long y, unsigned m, unsigned d) {
  y -= m <= 2;
  long era = (y >= 0 ? y : y - 399) / 400;
  unsigned yoe = (unsigned)(y - era * 400);
  unsigned doy = (153u * (m + (m > 2 ? -3u : 9u)) + 2u) / 5u + d - 1u;
  unsigned doe = yoe * 365u + yoe / 4u - yoe / 100u + doy;
  return era * 146097L + (long)doe - 719468L;
}

static inline void haCivilFromDays(long z, int &y, int &m, int &d) {
  z += 719468L;
  long era = (z >= 0 ? z : z - 146096L) / 146097L;
  unsigned doe = (unsigned)(z - era * 146097L);
  unsigned yoe = (doe - doe / 1460u + doe / 36524u - doe / 146096u) / 365u;
  unsigned doy = doe - (365u * yoe + yoe / 4u - yoe / 100u);
  unsigned mp = (5u * doy + 2u) / 153u;
  d = (int)(doy - (153u * mp + 2u) / 5u + 1u);
  m = (int)(mp + (mp < 10u ? 3u : -9u));
  y = (int)(yoe + era * 400L) + (m <= 2 ? 1 : 0);
}

struct HaState {
  // weather
  WeatherKind weather = WEATHER_UNKNOWN;
  String condition = "--";
  float outsideTemp = NAN;
  float humidity = NAN;
  float cloudCover = NAN;   // 0..100 % from the weather entity
  float pressure = NAN;     // hPa from weather entity (fallback)

  // knobs
  float targetDay = 22.0f;
  float targetNight = 22.0f;
  bool climateOn = false;

  // indoor sensors
  float roomTemp = NAN;
  float roomHumidity = NAN;
  float co2 = NAN;
  float aqi = NAN;

  // weekly forecast
  ForecastDay forecast[HA_FORECAST_DAYS];
  uint8_t forecastDays = 0;
  bool forecastValid = false;

  bool online = false;
  String status = "Connecting...";
  String host = "";
};

class HomeAssistant {
public:
  HaState state;

  void begin() {
    Serial.println("[HA] begin");
    connectWiFi();
    Serial.printf("[WiFi] status=%d ip=%s\n", WiFi.status(), WiFi.localIP().toString().c_str());
    if (WiFi.status() != WL_CONNECTED) {
      state.status = "Wi-Fi: " WIFI_SSID " failed";
      return;
    }
    syncTime();
    Serial.println("[Time] synced");
    state.status = "Looking for HA...";
    if (!discoverHost()) {
      Serial.println("[HA] host discovery failed");
      state.status = "HA not found";
      return;
    }
    Serial.printf("[HA] found at %s (%s)\n", state.host.c_str(), base.c_str());
    state.status = state.host;
    poll();
    fetchForecast();
    lastForecast = millis();
  }

  void loop() {
    if (WiFi.status() != WL_CONNECTED) {
      state.online = false;
      state.status = "Wi-Fi offline";
      return;
    }
    unsigned long now = millis();
    if (now - lastPoll >= HA_POLL_INTERVAL_MS) {
      lastPoll = now;
      poll();
    }
    if (base.length() && (lastForecast == 0 || now - lastForecast >= HA_FORECAST_INTERVAL_MS)) {
      bool ok = fetchForecast();
      lastForecast = now;
      // retry sooner while the list is still empty
      if (!ok) lastForecast = now - HA_FORECAST_INTERVAL_MS + 60000UL;
    }
  }

  // day == true -> day knob, false -> night knob.
  // Night is hard-capped in firmware at TEMP_NIGHT_MAX (+22 C).
  bool setTarget(bool day, float value) {
    if (!day && value > TEMP_NIGHT_MAX) value = TEMP_NIGHT_MAX;
    if (value < TEMP_MIN) value = TEMP_MIN;
    if (value > TEMP_MAX) value = TEMP_MAX;
    const char *entity = day ? HA_TARGET_DAY : HA_TARGET_NIGHT;
    (day ? state.targetDay : state.targetNight) = value;
    String body = "{\"entity_id\":\"";
    body += entity;
    body += "\",\"value\":" + String(value, 1) + "}";
    if (post("/api/services/input_number/set_value", body)) {
      state.status = String(day ? "День" : "Ночь") + " -> " + String(value, 1) + " C";
      return true;
    }
    state.status = "Ошибка записи: " + lastError;
    return false;
  }

  bool setClimate(bool on) {
    if (strlen(HA_CLIMATE) == 0) return false;
    String body = "{\"entity_id\":\"" HA_CLIMATE "\",\"hvac_mode\":\"";
    body += on ? "heat" : "off";
    body += "\"}";
    if (post("/api/services/climate/set_hvac_mode", body)) {
      state.climateOn = on;
      return true;
    }
    return false;
  }

private:
  String base;
  String lastError;
  unsigned long lastPoll = 0;
  unsigned long lastForecast = 0;
  WiFiClientSecure secure;

  // Weekly forecast through the get_forecasts service (response variant).
  bool fetchForecast() {
    if (base.length() == 0) return false;
    yield();

    HTTPClient http;
    http.setConnectTimeout(2000);
    http.setTimeout(5000);
    if (!http.begin(base + "/api/services/weather/get_forecasts?return_response=true")) {
      lastError = "fc begin";
      return false;
    }
    http.addHeader("Authorization", String("Bearer ") + HA_TOKEN);
    http.addHeader("Content-Type", "application/json");

    String body = "{\"entity_id\":\"" HA_WEATHER "\",\"type\":\"" HA_FORECAST_TYPE "\"}";
    int code = http.POST(body);
    if (code != 200) {
      lastError = "fc HTTP " + String(code);
      http.end();
      Serial.printf("[HA] forecast HTTP %d\n", code);
      return false;
    }

    // Only keep the few fields the UI needs; the full answer is ~4 KB.
    JsonDocument filter;
    JsonObject f0 = filter["service_response"][HA_WEATHER]["forecast"][0].to<JsonObject>();
    f0["condition"] = true;
    f0["datetime"] = true;
    f0["temperature"] = true;
    f0["templow"] = true;
    f0["precipitation_probability"] = true;

    JsonDocument doc;
    DeserializationError err =
        deserializeJson(doc, http.getStream(), DeserializationOption::Filter(filter));
    http.end();
    if (err) {
      lastError = "fc json";
      Serial.printf("[HA] forecast json: %s\n", err.c_str());
      return false;
    }

    JsonArray arr = doc["service_response"][HA_WEATHER]["forecast"].as<JsonArray>();
    uint8_t n = 0;
    for (JsonObject day : arr) {
      if (n >= HA_FORECAST_DAYS) break;
      ForecastDay &d = state.forecast[n];
      d.weather = mapWeather(day["condition"].as<String>());
      d.tmax = day["temperature"] | NAN;
      d.tmin = day["templow"] | NAN;
      d.precip = day["precipitation_probability"] | NAN;

      int yy = 0, mm = 1, dd = 1, hh = 0, mi = 0;
      const char *dt = day["datetime"] | "";
      if (sscanf(dt, "%d-%d-%dT%d:%d", &yy, &mm, &dd, &hh, &mi) == 5) {
        long secs = haDaysFromCivil(yy, (unsigned)mm, (unsigned)dd) * 86400L +
                    hh * 3600L + mi * 60L + TZ_OFFSET_SECONDS;
        long days = secs / 86400L;
        if (secs < 0 && secs % 86400L != 0) days--;
        int ly, lm, ld;
        haCivilFromDays(days, ly, lm, ld);
        d.mday = (int8_t)ld;
        d.mon = (int8_t)lm;
        d.wday = (int8_t)(((days + 4) % 7 + 7) % 7);
      }
      n++;
    }

    state.forecastDays = n;
    state.forecastValid = n > 0;
    if (n) {
      Serial.printf("[HA] forecast %u days:", (unsigned)n);
      for (uint8_t i = 0; i < n; i++) {
        const ForecastDay &d = state.forecast[i];
        Serial.printf(" [%u %02d.%02d k=%d %.1f/%.1f p=%.0f]", (unsigned)i, d.mday, d.mon,
                      (int)d.weather, d.tmax, d.tmin, d.precip);
      }
      Serial.println();
    } else {
      Serial.println("[HA] forecast empty");
    }
    return n > 0;
  }

  void connectWiFi() {
    WiFi.mode(WIFI_STA);
    WiFi.setSleep(false);
    WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
    uint32_t t0 = millis();
    while (WiFi.status() != WL_CONNECTED && millis() - t0 < 20000) delay(250);
  }

  void syncTime() {
    configTime(TZ_OFFSET_SECONDS, 0, "pool.ntp.org", "time.nist.gov");
    struct tm ti;
    uint32_t t0 = millis();
    while (!getLocalTime(&ti, 200) && millis() - t0 < 8000) delay(100);
  }

  bool discoverHost() {
    MDNS.begin("cyd-weather");
    for (const char *candidate : HA_HOST_CANDIDATES) {
      if (candidate == nullptr || strlen(candidate) == 0) continue;
      String url = "http://";
      if (strstr(candidate, ".local") != nullptr) {
        IPAddress ip = MDNS.queryHost(candidate, 1200);
        uint32_t raw = (uint32_t)ip;
        if (raw == 0 || raw == 0xFFFFFFFFu) continue;
        url += ip.toString();
      } else {
        url += candidate;
      }
      url += ":" + String(HA_PORT);
      Serial.printf("[HA] probing %s -> %s\n", candidate, url.c_str());
      if (probe(url)) {
        base = url;
        state.host = candidate;
        return true;
      }
    }
    return false;
  }

  bool probe(const String &root) {
    HTTPClient http;
    http.setConnectTimeout(1500);
    http.setTimeout(1500);
    if (!http.begin(root + "/api/")) return false;
    http.addHeader("Authorization", String("Bearer ") + HA_TOKEN);
    int code = http.GET();
    http.end();
    return code == 200 || code == 401;
  }

  String stateOf(const char *entity) {
    if (entity == nullptr || strlen(entity) == 0) return "";
    yield();
    HTTPClient http;
    http.setConnectTimeout(1500);
    http.setTimeout(HA_HTTP_TIMEOUT_MS);
    if (!http.begin(base + "/api/states/" + entity)) return "";
    http.addHeader("Authorization", String("Bearer ") + HA_TOKEN);
    int code = http.GET();
    String out;
    if (code == 200) {
      JsonDocument doc;
      if (!deserializeJson(doc, http.getStream())) out = doc["state"].as<String>();
      else lastError = "json";
    } else {
      lastError = "HTTP " + String(code);
    }
    http.end();
    out.trim();
    if (out == "unknown" || out == "unavailable" || out == "None") out = "";
    return out;
  }

  void poll() {
    if (base.length() == 0 && !discoverHost()) {
      state.online = false;
      state.status = "HA not found";
      return;
    }

    bool any = false;
    String s;

    // ----- weather entity -----
    {
      HTTPClient http;
      http.setConnectTimeout(1500);
      http.setTimeout(HA_HTTP_TIMEOUT_MS);
      yield();
      if (http.begin(base + "/api/states/" + HA_WEATHER)) {
        http.addHeader("Authorization", String("Bearer ") + HA_TOKEN);
        int code = http.GET();
        if (code == 200) {
          JsonDocument doc;
          if (!deserializeJson(doc, http.getStream())) {
            state.condition = doc["state"].as<String>();
            state.weather = mapWeather(state.condition);
            JsonObject a = doc["attributes"];
            float t = a["temperature"] | NAN;
            if (!isnan(t)) state.outsideTemp = t;
            float h = a["humidity"] | NAN;
            if (!isnan(h)) state.humidity = h;
            float c = a["cloud_coverage"] | NAN;
            if (!isnan(c)) state.cloudCover = c;
            float p = a["pressure"] | NAN;
            if (!isnan(p)) state.pressure = p;  // hPa
            any = true;
          }
        } else {
          lastError = "weather " + String(code);
        }
        http.end();
      }
    }

    s = stateOf(HA_TARGET_DAY);
    if (s.length()) { state.targetDay = s.toFloat(); any = true; }
    s = stateOf(HA_TARGET_NIGHT);
    if (s.length()) { state.targetNight = s.toFloat(); any = true; }

    s = stateOf(HA_ROOM_TEMP);
    if (s.length()) { state.roomTemp = s.toFloat(); any = true; }
    s = stateOf(HA_HUMIDITY);
    if (s.length()) {
      float v = s.toFloat();
      state.roomHumidity = v;
      if (isnan(state.humidity)) state.humidity = v;
      any = true;
    }
    s = stateOf(HA_CO2);
    if (s.length()) { state.co2 = s.toFloat(); any = true; }
    s = stateOf(HA_AQI);
    if (s.length()) { state.aqi = s.toFloat(); any = true; }

    s = stateOf(HA_CLIMATE);
    if (s.length()) {
      state.climateOn = (s == "heat" || s == "cool" || s == "auto" || s == "heat_cool");
      any = true;
    }

    // enforce night cap on values coming from HA too
    if (state.targetNight > TEMP_NIGHT_MAX) state.targetNight = TEMP_NIGHT_MAX;

    state.online = any;
    state.status = any ? state.host : ("HA: " + lastError);
    Serial.printf("[HA] ok=%d out=%.1f room=%.1f day=%.1f night=%.1f clouds=%.0f\n",
                  any, state.outsideTemp, state.roomTemp, state.targetDay,
                  state.targetNight, state.cloudCover);
  }

  bool post(const char *path, const String &body) {
    HTTPClient http;
    http.setConnectTimeout(1500);
    http.setTimeout(HA_HTTP_TIMEOUT_MS);
    yield();
    if (!http.begin(base + path)) return false;
    http.addHeader("Authorization", String("Bearer ") + HA_TOKEN);
    http.addHeader("Content-Type", "application/json");
    int code = http.POST(body);
    http.end();
    if (code >= 200 && code < 300) return true;
    lastError = "HTTP " + String(code);
    return false;
  }

  static WeatherKind mapWeather(const String &raw) {
    String s = raw;
    s.toLowerCase();
    if (s == "clear" || s == "sunny" || s == "clear-night") return WEATHER_CLEAR;
    if (s == "partlycloudy" || s == "partly_cloudy") return WEATHER_PARTLY;
    if (s == "cloudy" || s == "overcast") return WEATHER_CLOUDY;
    if (s.indexOf("lightning") >= 0 || s.indexOf("storm") >= 0) return WEATHER_STORM;
    if (s.indexOf("rain") >= 0 || s.indexOf("pour") >= 0 || s.indexOf("shower") >= 0) return WEATHER_RAIN;
    if (s.indexOf("snow") >= 0 || s.indexOf("sleet") >= 0 || s.indexOf("hail") >= 0) return WEATHER_SNOW;
    if (s.indexOf("fog") >= 0 || s.indexOf("mist") >= 0 || s.indexOf("haze") >= 0) return WEATHER_FOG;
    return WEATHER_UNKNOWN;
  }
};

inline String weatherLabel(const HaState &s) {
  switch (s.weather) {
    case WEATHER_CLEAR:  return "Ясно";
    case WEATHER_PARTLY: return "Переменная облачность";
    case WEATHER_CLOUDY: return "Облачно";
    case WEATHER_RAIN:   return "Дождь";
    case WEATHER_STORM:  return "Гроза";
    case WEATHER_SNOW:   return "Снег";
    case WEATHER_FOG:    return "Туман";
    default:             return s.condition.length() ? s.condition : "Погода";
  }
}
