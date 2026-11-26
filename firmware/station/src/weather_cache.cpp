// SPDX-License-Identifier: GPL-3.0-only

#include "weather_cache.h"

#include <ArduinoJson.h>
#include <Preferences.h>
#include <math.h>
#include <stdio.h>

#include "app_config.h"

namespace {
constexpr char kNamespace[] = "weather";
constexpr char kCacheKey[] = "snapshot";
constexpr uint8_t kCacheVersion = 2;
}

namespace WeatherCache {

bool save(const WeatherSnapshot& snapshot) {
  if (!snapshot.currentValid) return false;

  JsonDocument doc;
  doc["v"] = kCacheVersion;
  doc["temp"] = snapshot.temperatureC;
  doc["pressure"] = snapshot.pressureHpa;
  doc["kind"] = static_cast<uint8_t>(snapshot.kind);
  doc["aqi"] = snapshot.airQualityIndex;
  doc["pm25"] = snapshot.pm25;
  doc["pm10"] = snapshot.pm10;
  doc["airValid"] = snapshot.airQualityValid;
  doc["updated"] = static_cast<int64_t>(snapshot.updatedAtEpoch);

  JsonArray forecast = doc["forecast"].to<JsonArray>();
  for (uint8_t i = 0; i < AppConfig::kForecastPoints; ++i) {
    JsonObject point = forecast.add<JsonObject>();
    point["t"] = snapshot.forecast[i].temperatureC;
    point["h"] = snapshot.forecast[i].hour;
    point["p"] = snapshot.forecast[i].precipitationProbabilityPercent;
    point["pv"] = snapshot.forecast[i].precipitationValid;
    point["v"] = snapshot.forecast[i].valid;
  }

  String serialized;
  serializeJson(doc, serialized);

  Preferences preferences;
  if (!preferences.begin(kNamespace, false)) return false;
  const size_t written = preferences.putString(kCacheKey, serialized);
  preferences.end();
  return written > 0;
}

bool load(WeatherSnapshot& snapshot) {
  Preferences preferences;
  if (!preferences.begin(kNamespace, true)) return false;
  const String serialized = preferences.getString(kCacheKey, "");
  preferences.end();

  if (serialized.length() == 0) return false;

  JsonDocument doc;
  if (deserializeJson(doc, serialized)) return false;
  if ((doc["v"] | 0) != kCacheVersion) return false;

  WeatherSnapshot loaded {};
  WeatherService::reset(loaded);

  const float temperature = doc["temp"] | NAN;
  const int kind = doc["kind"] | static_cast<int>(WeatherKind::kUnknown);
  if (isnan(temperature) || kind < static_cast<int>(WeatherKind::kMist) ||
      kind > static_cast<int>(WeatherKind::kUnknown)) {
    return false;
  }

  loaded.temperatureC = temperature;
  loaded.pressureHpa = doc["pressure"] | 0;
  loaded.kind = static_cast<WeatherKind>(kind);
  loaded.currentValid = true;

  loaded.airQualityIndex = doc["aqi"] | 0;
  loaded.pm25 = doc["pm25"] | NAN;
  loaded.pm10 = doc["pm10"] | NAN;
  loaded.airQualityValid = doc["airValid"] | false;
  loaded.updatedAtEpoch =
      static_cast<time_t>(doc["updated"].as<int64_t>());

  const JsonArrayConst forecast = doc["forecast"].as<JsonArrayConst>();
  if (forecast.size() != AppConfig::kForecastPoints) return false;

  for (uint8_t i = 0; i < AppConfig::kForecastPoints; ++i) {
    const JsonObjectConst point = forecast[i].as<JsonObjectConst>();
    loaded.forecast[i].temperatureC = point["t"] | NAN;
    loaded.forecast[i].hour = point["h"] | -1;
    loaded.forecast[i].precipitationProbabilityPercent = point["p"] | 0;
    loaded.forecast[i].precipitationValid = point["pv"] | false;
    loaded.forecast[i].valid = point["v"] | false;
  }

  snapshot = loaded;
  return true;
}

}  // namespace WeatherCache
