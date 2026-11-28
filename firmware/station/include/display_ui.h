// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <Arduino.h>

#include "sensor_data.h"
#include "weather_service.h"

namespace DisplayUi {
void begin();
void render(const WeatherSnapshot&, const SensorReading&, uint8_t sensorPage);
void renderGallery(const uint8_t* bitmap);
void renderInfo(const String& lastIp, const String& hostname,
                const String& panelUrl, uint32_t uptimeMinutes,
                bool apActive);
void renderSetup(const String& ssid, const String& apPassword,
                 const String& adminUser, const String& adminPassword,
                 const String& portalUrl, const String& projectUrl);
}  // namespace DisplayUi
