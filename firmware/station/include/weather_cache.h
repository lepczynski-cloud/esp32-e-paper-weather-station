// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include "weather_service.h"

namespace WeatherCache {

// Loads the last successfully downloaded weather snapshot from ESP32 NVS.
bool load(WeatherSnapshot& snapshot);

// Stores one compact JSON snapshot in ESP32 NVS. Called only after a successful
// weather refresh, so offline operation never overwrites the last good data.
bool save(const WeatherSnapshot& snapshot);

}  // namespace WeatherCache
