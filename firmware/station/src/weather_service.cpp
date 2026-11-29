// SPDX-License-Identifier: GPL-3.0-only
#include "weather_service.h"
#include <ArduinoJson.h>
#include <HTTPClient.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <math.h>
#include <time.h>
#include "ca_roots.h"
#include "settings.h"

namespace {
WeatherService::ServiceCallback serviceCallback = nullptr;

void serviceUi() {
  if (serviceCallback != nullptr) serviceCallback();
}

void cooperativeDelay(const uint32_t durationMs) {
  const uint32_t startedAt = millis();
  while (millis() - startedAt < durationMs) {
    serviceUi();
    delay(20);
  }
}

WeatherKind classifyWmo(int code) {
  if (code == 0) return WeatherKind::kClear;
  if (code <= 3) return WeatherKind::kClouds;
  if (code == 45 || code == 48) return WeatherKind::kMist;
  if (code >= 95) return WeatherKind::kThunderstorm;
  if (code >= 71 && code <= 77) return WeatherKind::kSnow;
  if (code >= 51 && code <= 82) return WeatherKind::kRain;
  return WeatherKind::kUnknown;
}

bool downloadJson(const String& url, JsonDocument& document, String& error) {
  for (int attempt = 0; attempt < AppConfig::kHttpAttempts; ++attempt) {
    WiFiClientSecure tls;
    tls.setCACert(kTrustedApiRoots);  // Verify the remote host using pinned public CA trust anchors.
    HTTPClient http;
    http.setTimeout(AppConfig::kHttpTimeoutMs);
    http.useHTTP10(true);
    if (!http.begin(tls, url)) {
      error = "HTTP initialization failed";
    } else {
      serviceUi();
      int code = http.GET();
      serviceUi();
      if (code == 200) {
        document.clear();
        DeserializationError jsonError = deserializeJson(document, http.getStream());
        http.end();
        if (!jsonError) return true;
        error = String("JSON error: ") + jsonError.c_str();
        return false;
      }
      error = String("HTTP ") + code;
      http.end();
      if (code == 400 || code == 401 || code == 403 || code == 404) return false;
    }
    cooperativeDelay(400);
  }
  return false;
}
}

namespace WeatherService {
void setServiceCallback(const ServiceCallback callback) {
  serviceCallback = callback;
}

void reset(WeatherSnapshot& d) {
  memset(&d, 0, sizeof(d));
  snprintf(d.city, sizeof(d.city), "%s", SettingsStore::settings.city.c_str());
  d.temperatureC = NAN;
  d.pm25 = d.pm10 = NAN;
  d.kind = WeatherKind::kUnknown;
  for (auto& p : d.forecast) { p.temperatureC = NAN; p.hour = -1; }
}

bool fetch(WeatherSnapshot& data, String& error) {
  if (WiFi.status() != WL_CONNECTED) { error = "Wi-Fi unavailable"; return false; }
  // Current conditions plus eight hourly samples. An hourly precipitation
  // probability is NOT a three-hour rainfall total.
  const auto& cfg = SettingsStore::settings;
  String url = "https://api.open-meteo.com/v1/forecast?latitude=";
  url += String(cfg.latitude, 5);
  url += "&longitude=";
  url += String(cfg.longitude, 5);
  url += "&current=temperature_2m,pressure_msl,weather_code";
  url += "&hourly=temperature_2m,precipitation_probability";
  url += "&forecast_hours=24&timezone=auto&timeformat=unixtime";
  JsonDocument document;
  if (!downloadJson(url, document, error)) return false;
  const float temp = document["current"]["temperature_2m"] | NAN;
  const int wmo = document["current"]["weather_code"] | -1;
  const float pressure = document["current"]["pressure_msl"] | NAN;
  JsonArrayConst times = document["hourly"]["time"].as<JsonArrayConst>();
  JsonArrayConst temperatures = document["hourly"]["temperature_2m"].as<JsonArrayConst>();
  JsonArrayConst probabilities = document["hourly"]["precipitation_probability"].as<JsonArrayConst>();
  if (!isfinite(temp) || wmo < 0 || times.size() < 22 || temperatures.size() < 22) {
    error = "Incomplete forecast from Open-Meteo";
    return false;
  }
  WeatherSnapshot next;
  reset(next);
  next.temperatureC = temp;
  next.pressureHpa = isfinite(pressure) && pressure > 0 && pressure < 2000 ? lroundf(pressure) : 0;
  next.kind = classifyWmo(wmo);
  next.currentValid = true;
  next.updatedAtEpoch = time(nullptr);
  // Display eight points, three hours apart, like the original station.
  const uint8_t indexes[] = {0,3,6,9,12,15,18,21};
  for (int i = 0; i < 8; ++i) {
    const uint8_t index = indexes[i];
    const float value = temperatures[index] | NAN;
    const time_t timestamp = times[index] | static_cast<time_t>(0);
    if (!isfinite(value) || timestamp < 1000000000) continue;
    auto& point = next.forecast[i];
    point.temperatureC = value;
    struct tm local {};
    localtime_r(&timestamp, &local);
    point.hour = static_cast<int8_t>(local.tm_hour);
    point.valid = true;
    if (index < probabilities.size() && !probabilities[index].isNull()) {
      const float percent = probabilities[index].as<float>();
      if (isfinite(percent) && percent >= 0 && percent <= 100) {
        point.precipitationValid = true;
        point.precipitationProbabilityPercent = static_cast<uint8_t>(roundf(percent));
      }
    }
    Serial.printf("Forecast %d: %.1f C, P=%s%d%%\n", i, value,
                  point.precipitationValid ? "" : "n/a ",
                  point.precipitationValid ? point.precipitationProbabilityPercent : 0);
  }
  // Air quality is optional; a failed request must not invalidate the weather.
  String air = "https://air-quality-api.open-meteo.com/v1/air-quality?latitude=";
  air += String(cfg.latitude, 5);
  air += "&longitude=";
  air += String(cfg.longitude, 5);
  air += "&current=european_aqi,pm2_5,pm10";
  JsonDocument airDoc;
  String airError;
  if (downloadJson(air, airDoc, airError)) {
    int aqi = airDoc["current"]["european_aqi"] | -1;
    float pm = airDoc["current"]["pm2_5"] | NAN;
    if (aqi >= 0 && aqi < 256 && isfinite(pm)) {
      next.airQualityValid = true;
      next.airQualityIndex = aqi;
      next.pm25 = pm;
      next.pm10 = airDoc["current"]["pm10"] | NAN;
    }
  } else Serial.println(String("Optional air quality failed: ") + airError);
  data = next;
  return true;
}
}
