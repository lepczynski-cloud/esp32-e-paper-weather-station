// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include "sensor_data.h"

namespace LocalSensor {

void begin();
SensorReading readWithRetries();

}  // namespace LocalSensor
