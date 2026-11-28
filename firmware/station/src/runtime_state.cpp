// SPDX-License-Identifier: GPL-3.0-only
#include "runtime_state.h"

namespace RuntimeState {
WeatherSnapshot weather {};
SensorReading localSensor = SensorData::invalidReading();
String lastConnectedIp;
String lastError;
bool galleryMode = false;
bool infoMode = false;
bool isUpdating = false;
int imageIndex = 0;
uint8_t sensorPage = 0;
uint32_t lastRefreshCompletedMs = 0;
}  // namespace RuntimeState
