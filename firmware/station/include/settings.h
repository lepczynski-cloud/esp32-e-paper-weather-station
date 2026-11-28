// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <Arduino.h>
#include <ArduinoJson.h>

#include "app_config.h"

struct NodeConfig {
  String id = "";
  String name = "Greenhouse";
  String host = "";
  String secret = "";
  String insideLabel = "Inside";
  String outsideLabel = "Outside";
  bool enabled = true;
};

struct StationSettings {
  String ssid = "";
  String wifiPassword = "";
  String apPassword = "";
  String adminPassword = "";
  String city = "Poznan";
  String timezone = AppConfig::kTimeZone;
  float latitude = 52.4064f;
  float longitude = 16.9252f;
  uint16_t weatherMinutes = 60;
  uint16_t sensorMinutes = 15;
  uint16_t galleryMinutes = 30;
  bool bootGallery = false;
  NodeConfig nodes[AppConfig::kMaxNodes];
  uint8_t nodeCount = 0;
};

namespace SettingsStore {
extern StationSettings settings;
void begin();
bool save();
void writePublicJson(JsonDocument& doc);
bool applyJson(JsonVariantConst src, String& error);
String deviceId();
String setupSSID();
String hostname();
bool adminPasswordIsDefault();
}  // namespace SettingsStore
