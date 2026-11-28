// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <Arduino.h>
#include <stdint.h>
#include "sensor_data.h"
#include "weather_service.h"

namespace RuntimeState {
extern WeatherSnapshot weather;
extern SensorReading localSensor;
extern String lastConnectedIp;
extern String lastError;
extern bool galleryMode;
extern bool infoMode;
extern bool isUpdating;
extern int imageIndex;
extern uint8_t sensorPage;
extern uint32_t lastRefreshCompletedMs;
}  // namespace RuntimeState
