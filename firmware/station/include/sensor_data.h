// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <math.h>
#include <time.h>

struct SensorReading {
  float temperatureC;
  float humidityPercent;
  time_t updatedAtEpoch;
  bool valid;
  bool fresh;
};
namespace SensorData {
inline SensorReading invalidReading() {
  return SensorReading {NAN, NAN, 0, false, false};
}
}
