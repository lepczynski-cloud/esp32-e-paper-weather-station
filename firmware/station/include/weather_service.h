// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <Arduino.h>
#include <stdint.h>
#include <time.h>
#include "app_config.h"

enum class WeatherKind : uint8_t { kMist, kClouds, kThunderstorm, kClear, kSnow, kRain, kUnknown };
struct ForecastPoint { float temperatureC; int8_t hour; uint8_t precipitationProbabilityPercent; bool precipitationValid; bool valid; };
struct WeatherSnapshot {
  char city[32];
  float temperatureC;
  uint16_t pressureHpa;
  WeatherKind kind;
  bool currentValid;
  uint8_t airQualityIndex;
  float pm25;
  float pm10;
  bool airQualityValid;
  time_t updatedAtEpoch;
  ForecastPoint forecast[AppConfig::kForecastPoints];
};
namespace WeatherService {
using ServiceCallback = void (*)();
void setServiceCallback(ServiceCallback callback);
void reset(WeatherSnapshot& snapshot);
bool fetch(WeatherSnapshot& snapshot, String& error);
}
