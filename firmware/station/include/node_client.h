// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <Arduino.h>

#include "sensor_data.h"
#include "settings.h"

namespace NodeClient {
using ServiceCallback = void (*)();

struct Entry {
  String name;
  String nodeName;
  String state;
  SensorReading reading {NAN, NAN, 0, false, false};
  int rssiDbm = 0;
  uint32_t ageSeconds = 0;
};

constexpr uint8_t kMaxReadings = AppConfig::kMaxNodes * 2;
extern Entry readings[kMaxReadings];
extern uint8_t readingCount;
void setServiceCallback(ServiceCallback callback);
void refresh();
void refreshOffline();
}  // namespace NodeClient
