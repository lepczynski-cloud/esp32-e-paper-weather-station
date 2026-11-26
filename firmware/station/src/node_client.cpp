// SPDX-License-Identifier: GPL-3.0-only
#include "node_client.h"
#include <ArduinoJson.h>
#include <HTTPClient.h>
#include <WiFi.h>
#include <math.h>
#include <time.h>

namespace NodeClient {
Entry readings[kMaxReadings];
uint8_t readingCount = 0;

namespace {
String shortName(const String& node, const String& label) {
  // All configured sensor rows must remain visible when readings are missing.
  const String prefix = node.substring(0, 6);
  const size_t remaining = 13 > prefix.length() + 1 ? 13 - prefix.length() - 1 : 1;
  return prefix + " " + label.substring(0, remaining);
}
// Append a configured sensor slot without assigning a braced initializer to
// Entry. The ESP32 toolchain uses gnu++11, where that assignment is not valid
// with Entry's default member initializer.
void appendSensor(const String& label) {
  if (readingCount >= kMaxReadings) return;
  Entry& slot = readings[readingCount];
  slot.name = label;
  slot.reading = SensorData::invalidReading();
  ++readingCount;
}

SensorReading parse(JsonVariantConst entry) {
  SensorReading result = SensorData::invalidReading();
  if (!(entry["valid"] | false) || !(entry["fresh"] | false)) return result;
  const float t = entry["temperature_c"] | NAN;
  const float h = entry["humidity_percent"] | NAN;
  if (!isfinite(t) || !isfinite(h) || h < 0 || h > 100 || t < -40 || t > 80)
    return result;
  result.temperatureC = t;
  result.humidityPercent = h;
  result.updatedAtEpoch = time(nullptr);
  result.valid = result.fresh = true;
  return result;
}
bool fetch(const NodeConfig& node, SensorReading& first, SensorReading& second) {
  if (node.password.isEmpty()) return false;
  for (int attempt = 1; attempt <= 3; ++attempt) {
    HTTPClient http;
    const String url = "http://" + node.ip + "/api/v1/readings";
    if (!http.begin(url)) break;
    http.setConnectTimeout(3000);
    http.setTimeout(16000); // Node may retry both DHT11 sensors four times.
    http.useHTTP10(true);
    http.setAuthorization(node.user.c_str(), node.password.c_str());
    const int status = http.GET();
    bool success = false;
    if (status == HTTP_CODE_OK) {
      JsonDocument json;
      if (!deserializeJson(json, http.getStream()) && (json["schema"] | 0) == 1) {
        first = parse(json["inside"]);
        second = parse(json["outside"]);
        success = true;
      }
    }
    http.end();
    if (success) return true; // DHT11 itself already has independent retries.
    Serial.printf("Sensor node %s at %s: attempt %d/3 failed (HTTP %d)\n",
                  node.name.c_str(), node.ip.c_str(), attempt, status);
    if (status == HTTP_CODE_UNAUTHORIZED || status == HTTP_CODE_FORBIDDEN) break;
    if (attempt < 3) delay(400);
  }
  return false;
}
}

void refreshOffline() {
  readingCount = 0;
  const StationSettings& cfg = SettingsStore::settings;
  for (uint8_t i = 0; i < cfg.nodeCount; ++i) {
    const NodeConfig& n = cfg.nodes[i];
    if (!n.enabled || readingCount + 2 > kMaxReadings) continue;
    appendSensor(shortName(n.name, n.insideLabel));
    appendSensor(shortName(n.name, n.outsideLabel));
  }
}

void refresh() {
  readingCount = 0;
  const StationSettings& settings = SettingsStore::settings;
  for (uint8_t i = 0; i < settings.nodeCount; ++i) {
    const NodeConfig& node = settings.nodes[i];
    if (!node.enabled || readingCount + 2 > kMaxReadings) continue;
    // Reserve both entries before attempting I/O. Never erase a configured
    // sensor's label just because this refresh failed.
    const uint8_t start = readingCount;
    appendSensor(shortName(node.name, node.insideLabel));
    appendSensor(shortName(node.name, node.outsideLabel));
    if (node.ip.isEmpty()) continue;
    SensorReading inside = SensorData::invalidReading();
    SensorReading outside = SensorData::invalidReading();
    if (fetch(node, inside, outside)) {
      readings[start].reading = inside;
      readings[start + 1].reading = outside;
    }
  }
}
} // namespace NodeClient
