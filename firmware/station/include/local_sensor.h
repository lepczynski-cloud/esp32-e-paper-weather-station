// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include "sensor_data.h"

namespace LocalSensor {

using ServiceCallback = void (*)();

void begin();
void setServiceCallback(ServiceCallback callback);
SensorReading readWithRetries();

}  // namespace LocalSensor
