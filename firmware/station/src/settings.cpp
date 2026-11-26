// SPDX-License-Identifier: GPL-3.0-only
#include "settings.h"
#include <Preferences.h>
#include <WiFi.h>
#include <esp_system.h>
#include <math.h>

namespace SettingsStore {
StationSettings settings;

namespace {
String randomPassword() {
  static const char alphabet[] = "ABCDEFGHJKLMNPQRSTUVWXYZabcdefghijkmnopqrstuvwxyz23456789";
  String result;
  for (int i = 0; i < 14; ++i) result += alphabet[esp_random() % (sizeof(alphabet) - 1)];
  return result;
}
bool printable(const String& s, size_t maxLength, bool allowEmpty = false) {
  if ((!allowEmpty && s.isEmpty()) || s.length() > maxLength) return false;
  for (size_t i = 0; i < s.length(); ++i) {
    if ((uint8_t)s[i] < 32 || (uint8_t)s[i] == 127) return false;
  }
  return true;
}
bool localHost(const String& ip) {
  IPAddress address;
  if (!address.fromString(ip)) return false;
  const uint8_t a = address[0], b = address[1];
  return a == 10 || (a == 172 && b >= 16 && b <= 31) ||
         (a == 192 && b == 168);
}
}
String deviceId() {
  uint64_t mac = ESP.getEfuseMac();
  char buffer[9];
  snprintf(buffer, sizeof(buffer), "%06lX", static_cast<unsigned long>(mac & 0xFFFFFF));
  return String(buffer);
}
String setupSSID() { return String("Epaper-Setup-") + deviceId(); }

void begin() {
  Preferences store;
  if (store.begin("ws-settings", true)) {
    const String text = store.getString("json", "");
    if (!text.isEmpty()) {
      JsonDocument data;
      if (!deserializeJson(data, text)) {
        settings.ssid = String(data["ssid"] | "");
        settings.wifiPassword = String(data["wifiPassword"] | "");
        settings.adminPassword = String(data["adminPassword"] | "");
        settings.city = String(data["city"] | "Poznan");
        settings.timezone = String(data["timezone"] | AppConfig::kTimeZone);
        settings.latitude = data["latitude"] | 52.4064f;
        settings.longitude = data["longitude"] | 16.9252f;
        settings.weatherMinutes = data["weatherMinutes"] | 60;
        settings.sensorMinutes = data["sensorMinutes"] | 60;
        settings.galleryMinutes = data["galleryMinutes"] | 30;
        settings.bootGallery = data["bootGallery"] | false;
        settings.wifiAlwaysOn = data["wifiAlwaysOn"] | false;
        JsonArrayConst nodes = data["nodes"].as<JsonArrayConst>();
        for (JsonVariantConst item : nodes) {
          if (settings.nodeCount >= AppConfig::kMaxNodes) break;
          NodeConfig& n = settings.nodes[settings.nodeCount++];
          n.name = String(item["name"] | "Node");
          n.ip = String(item["ip"] | "");
          n.user = String(item["user"] | "station");
          n.password = String(item["password"] | "");
          n.insideLabel = String(item["insideLabel"] | "Inside");
          n.outsideLabel = String(item["outsideLabel"] | "Outside");
          n.enabled = item["enabled"] | true;
        }
      }
    }
    store.end();
  }
  if (settings.adminPassword.isEmpty()) {
    settings.adminPassword = randomPassword();
    save();
  }
}

bool save() {
  JsonDocument doc;
  doc["ssid"] = settings.ssid;
  doc["wifiPassword"] = settings.wifiPassword;
  doc["adminPassword"] = settings.adminPassword;
  doc["city"] = settings.city;
  doc["timezone"] = settings.timezone;
  doc["latitude"] = settings.latitude;
  doc["longitude"] = settings.longitude;
  doc["weatherMinutes"] = settings.weatherMinutes;
  doc["sensorMinutes"] = settings.sensorMinutes;
  doc["galleryMinutes"] = settings.galleryMinutes;
  doc["bootGallery"] = settings.bootGallery;
  doc["wifiAlwaysOn"] = settings.wifiAlwaysOn;
  JsonArray nodes = doc["nodes"].to<JsonArray>();
  for (uint8_t i = 0; i < settings.nodeCount; ++i) {
    JsonObject item = nodes.add<JsonObject>();
    const NodeConfig& n = settings.nodes[i];
    item["name"] = n.name;
    item["ip"] = n.ip;
    item["user"] = n.user;
    item["password"] = n.password;
    item["insideLabel"] = n.insideLabel;
    item["outsideLabel"] = n.outsideLabel;
    item["enabled"] = n.enabled;
  }
  String result;
  serializeJson(doc, result);
  if (result.length() > 6000) return false;
  Preferences store;
  if (!store.begin("ws-settings", false)) return false;
  size_t written = store.putString("json", result);
  store.end();
  return written > 0;
}

void writePublicJson(JsonDocument& doc) {
  doc["device"] = deviceId();
  doc["ssid"] = settings.ssid;
  doc["hasWifiPassword"] = !settings.wifiPassword.isEmpty();
  doc["city"] = settings.city;
  doc["timezone"] = settings.timezone;
  doc["latitude"] = settings.latitude;
  doc["longitude"] = settings.longitude;
  doc["weatherMinutes"] = settings.weatherMinutes;
  doc["sensorMinutes"] = settings.sensorMinutes;
  doc["galleryMinutes"] = settings.galleryMinutes;
  doc["bootGallery"] = settings.bootGallery;
  doc["wifiAlwaysOn"] = settings.wifiAlwaysOn;
  doc["ip"] = WiFi.localIP().toString();
  JsonArray nodes = doc["nodes"].to<JsonArray>();
  for (uint8_t i = 0; i < settings.nodeCount; ++i) {
    NodeConfig& n = settings.nodes[i];
    JsonObject o = nodes.add<JsonObject>();
    o["name"] = n.name;
    o["ip"] = n.ip;
    o["user"] = n.user;
    o["hasPassword"] = !n.password.isEmpty();
    o["insideLabel"] = n.insideLabel;
    o["outsideLabel"] = n.outsideLabel;
    o["enabled"] = n.enabled;
  }
}

bool applyJson(JsonVariantConst src, String& error) {
  if (!src.is<JsonObjectConst>()) { error = "Expected JSON object"; return false; }
  StationSettings next = settings;
  auto updateString = [&](const char* key, String& destination, size_t max, bool empty) -> bool {
    if (src[key].isNull()) return true;
    String value = src[key].as<String>();
    if (!printable(value, max, empty)) { error = String("Invalid field: ") + key; return false; }
    destination = value;
    return true;
  };
  if (!updateString("ssid", next.ssid, 32, true) ||
      !updateString("city", next.city, 30, false) ||
      !updateString("timezone", next.timezone, 72, false)) return false;
  String wifiPwd = src["wifiPassword"] | "";
  if (!wifiPwd.isEmpty()) {
    if (!printable(wifiPwd, 63) || wifiPwd.length() < 8) { error = "Wi-Fi password must be 8-63 characters"; return false; }
    next.wifiPassword = wifiPwd;
  }
  String adminPwd = src["adminPassword"] | "";
  if (!adminPwd.isEmpty()) {
    if (!printable(adminPwd, 64) || adminPwd.length() < 12) { error = "Admin password must be at least 12 characters"; return false; }
    next.adminPassword = adminPwd;
  }
  if (!src["latitude"].isNull()) next.latitude = src["latitude"].as<float>();
  if (!src["longitude"].isNull()) next.longitude = src["longitude"].as<float>();
  if (!isfinite(next.latitude) || next.latitude < -90 || next.latitude > 90 ||
      !isfinite(next.longitude) || next.longitude < -180 || next.longitude > 180) {
    error = "Invalid coordinates"; return false;
  }
  if (!src["weatherMinutes"].isNull()) next.weatherMinutes = src["weatherMinutes"].as<int>();
  if (!src["sensorMinutes"].isNull()) next.sensorMinutes = src["sensorMinutes"].as<int>();
  if (!src["galleryMinutes"].isNull()) next.galleryMinutes = src["galleryMinutes"].as<int>();
  if (next.weatherMinutes < 15 || next.weatherMinutes > 1440 ||
      next.sensorMinutes < 5 || next.sensorMinutes > 1440 ||
      next.galleryMinutes < 5 || next.galleryMinutes > 1440) {
    error = "Refresh intervals out of range"; return false;
  }
  if (!src["bootGallery"].isNull()) next.bootGallery = src["bootGallery"].as<bool>();
  if (!src["wifiAlwaysOn"].isNull()) next.wifiAlwaysOn = src["wifiAlwaysOn"].as<bool>();
  if (!src["nodes"].isNull()) {
    JsonArrayConst nodes = src["nodes"].as<JsonArrayConst>();
    if (nodes.isNull() || nodes.size() > AppConfig::kMaxNodes) { error = "Too many nodes (max 8)"; return false; }
    next.nodeCount = 0;
    for (JsonVariantConst item : nodes) {
      NodeConfig node;
      node.name = String(item["name"] | "");
      node.ip = String(item["ip"] | "");
      node.user = String(item["user"] | "station");
      node.insideLabel = String(item["insideLabel"] | "Inside");
      node.outsideLabel = String(item["outsideLabel"] | "Outside");
      node.enabled = item["enabled"] | true;
      // Keep the old credential when the browser sends a blank password.
      const String password = item["password"] | "";
      if (password.isEmpty() && next.nodeCount < settings.nodeCount &&
          settings.nodes[next.nodeCount].ip == node.ip) {
        node.password = settings.nodes[next.nodeCount].password;
      } else node.password = password;
      if (!printable(node.name, 16) || !printable(node.insideLabel, 14) ||
          !printable(node.outsideLabel, 14) || !printable(node.user, 20) ||
          !printable(node.password, 64, true) || !localHost(node.ip)) {
        error = "Invalid node entry; use private LAN IPv4 and short names"; return false;
      }
      next.nodes[next.nodeCount++] = node;
    }
  }
  settings = next;
  if (!save()) { error = "Could not save settings"; return false; }
  return true;
}
}
