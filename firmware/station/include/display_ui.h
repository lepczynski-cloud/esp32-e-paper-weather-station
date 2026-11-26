// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <Arduino.h>
#include "weather_service.h"
#include "sensor_data.h"

namespace DisplayUi {
void begin();
void render(const WeatherSnapshot&, const SensorReading&, uint8_t sensorPage);
void renderGallery(const uint8_t* bitmap);
void renderInfo(const String& lastIp, uint32_t uptimeMinutes);
void renderSetup(const String& ssid, const String& password, const String& address);
}
