// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <Arduino.h>
#include "settings.h"
#include "sensor_data.h"
namespace NodeClient {
struct Entry { String name; SensorReading reading {NAN,NAN,0,false,false}; };
constexpr uint8_t kMaxReadings = AppConfig::kMaxNodes * 2;
extern Entry readings[kMaxReadings];
extern uint8_t readingCount;
void refresh();
void refreshOffline();
}
