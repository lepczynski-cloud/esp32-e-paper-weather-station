// SPDX-License-Identifier: GPL-3.0-only
#include "settings.h"

#include <Preferences.h>
#include <WiFi.h>
#include <esp_system.h>
#include <math.h>

#include "project_info.h"

namespace SettingsStore {
StationSettings settings;

namespace {
String randomPassword(const size_t length) {
  static const char alphabet[] =
      "ABCDEFGHJKLMNPQRSTUVWXYZabcdefghijkmnopqrstuvwxyz23456789";
  String result;
  result.reserve(length);
  for (size_t i = 0; i < length; ++i) {
    result += alphabet[esp_random() % (sizeof(alphabet) - 1)];
  }
  return result;
}

bool printable(const String& value, const size_t maxLength,
               const bool allowEmpty = false) {
  if ((!allowEmpty && value.isEmpty()) || value.length() > maxLength) {
    return false;
  }
  for (size_t i = 0; i < value.length(); ++i) {
    const uint8_t character = static_cast<uint8_t>(value[i]);
    if (character < 32 || character == 127) return false;
  }
  return true;
}

bool localHost(const String& ip) {
  IPAddress address;
  if (!address.fromString(ip)) return false;
  const uint8_t a = address[0];
  const uint8_t b = address[1];
  return a == 10 || (a == 172 && b >= 16 && b <= 31) ||
         (a == 192 && b == 168);
}
}  // namespace

String deviceId() {
  const uint64_t mac = ESP.getEfuseMac();
  char buffer[9] = {};
  snprintf(buffer, sizeof(buffer), "%06lX",
           static_cast<unsigned long>(mac & 0xFFFFFF));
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
        settings.apPassword = String(data["apPassword"] | "");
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
          NodeConfig& node = settings.nodes[settings.nodeCount++];
          node.name = String(item["name"] | "Node");
          node.ip = String(item["ip"] | "");
          node.user = String(item["user"] | "station");
          node.password = String(item["password"] | "");
          node.insideLabel = String(item["insideLabel"] | "Inside");
          node.outsideLabel = String(item["outsideLabel"] | "Outside");
          node.enabled = item["enabled"] | true;
        }
      }
    }
    store.end();
  }

  bool generated = false;
  if (settings.apPassword.length() < 12) {
    settings.apPassword = randomPassword(14);
    generated = true;
  }
  if (settings.adminPassword.length() < 12) {
    settings.adminPassword = randomPassword(16);
    generated = true;
  }
  if (settings.adminPassword == settings.apPassword) {
    settings.adminPassword = randomPassword(16);
    generated = true;
  }
  if (generated) save();
}

bool save() {
  JsonDocument doc;
  doc["ssid"] = settings.ssid;
  doc["wifiPassword"] = settings.wifiPassword;
  doc["apPassword"] = settings.apPassword;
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
    const NodeConfig& node = settings.nodes[i];
    item["name"] = node.name;
    item["ip"] = node.ip;
    item["user"] = node.user;
    item["password"] = node.password;
    item["insideLabel"] = node.insideLabel;
    item["outsideLabel"] = node.outsideLabel;
    item["enabled"] = node.enabled;
  }

  String result;
  serializeJson(doc, result);
  if (result.length() > 6500) return false;

  Preferences store;
  if (!store.begin("ws-settings", false)) return false;
  const size_t written = store.putString("json", result);
  store.end();
  return written > 0;
}

void writePublicJson(JsonDocument& doc) {
  doc["device"] = deviceId();
  doc["version"] = ProjectInfo::kVersion;
  doc["projectUrl"] = ProjectInfo::kProjectUrl;
  doc["repositoryUrl"] = ProjectInfo::kRepositoryUrl;
  doc["setupSsid"] = setupSSID();
  doc["portalUser"] = ProjectInfo::kPortalUser;
  doc["ssid"] = settings.ssid;
  doc["hasWifiPassword"] = !settings.wifiPassword.isEmpty();
  doc["hasApPassword"] = !settings.apPassword.isEmpty();
  doc["hasAdminPassword"] = !settings.adminPassword.isEmpty();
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
    const NodeConfig& node = settings.nodes[i];
    JsonObject item = nodes.add<JsonObject>();
    item["name"] = node.name;
    item["ip"] = node.ip;
    item["user"] = node.user;
    item["hasPassword"] = !node.password.isEmpty();
    item["insideLabel"] = node.insideLabel;
    item["outsideLabel"] = node.outsideLabel;
    item["enabled"] = node.enabled;
  }
}

bool applyJson(JsonVariantConst source, String& error) {
  if (!source.is<JsonObjectConst>()) {
    error = "Expected JSON object";
    return false;
  }

  StationSettings next = settings;
  const auto updateString = [&](const char* key, String& destination,
                                const size_t maxLength,
                                const bool allowEmpty) -> bool {
    if (source[key].isNull()) return true;
    const String value = source[key].as<String>();
    if (!printable(value, maxLength, allowEmpty)) {
      error = String("Invalid field: ") + key;
      return false;
    }
    destination = value;
    return true;
  };

  if (!updateString("ssid", next.ssid, 32, true) ||
      !updateString("city", next.city, 30, false) ||
      !updateString("timezone", next.timezone, 72, false)) {
    return false;
  }

  const String wifiPassword = source["wifiPassword"] | "";
  if (!wifiPassword.isEmpty()) {
    if (!printable(wifiPassword, 63) || wifiPassword.length() < 8) {
      error = "Wi-Fi password must be 8-63 characters";
      return false;
    }
    next.wifiPassword = wifiPassword;
  }

  const String apPassword = source["apPassword"] | "";
  if (!apPassword.isEmpty()) {
    if (!printable(apPassword, 63) || apPassword.length() < 12) {
      error = "Setup Wi-Fi password must be at least 12 characters";
      return false;
    }
    next.apPassword = apPassword;
  }

  const String adminPassword = source["adminPassword"] | "";
  if (!adminPassword.isEmpty()) {
    if (!printable(adminPassword, 64) || adminPassword.length() < 12) {
      error = "Admin password must be at least 12 characters";
      return false;
    }
    next.adminPassword = adminPassword;
  }
  if (next.apPassword == next.adminPassword) {
    error = "Setup Wi-Fi and admin passwords must be different";
    return false;
  }

  if (!source["latitude"].isNull()) {
    next.latitude = source["latitude"].as<float>();
  }
  if (!source["longitude"].isNull()) {
    next.longitude = source["longitude"].as<float>();
  }
  if (!isfinite(next.latitude) || next.latitude < -90 || next.latitude > 90 ||
      !isfinite(next.longitude) || next.longitude < -180 ||
      next.longitude > 180) {
    error = "Invalid coordinates";
    return false;
  }

  if (!source["weatherMinutes"].isNull()) {
    next.weatherMinutes = source["weatherMinutes"].as<int>();
  }
  if (!source["sensorMinutes"].isNull()) {
    next.sensorMinutes = source["sensorMinutes"].as<int>();
  }
  if (!source["galleryMinutes"].isNull()) {
    next.galleryMinutes = source["galleryMinutes"].as<int>();
  }
  if (next.weatherMinutes < 15 || next.weatherMinutes > 1440 ||
      next.sensorMinutes < 5 || next.sensorMinutes > 1440 ||
      next.galleryMinutes < 5 || next.galleryMinutes > 1440) {
    error = "Refresh intervals out of range";
    return false;
  }

  if (!source["bootGallery"].isNull()) {
    next.bootGallery = source["bootGallery"].as<bool>();
  }
  if (!source["wifiAlwaysOn"].isNull()) {
    next.wifiAlwaysOn = source["wifiAlwaysOn"].as<bool>();
  }

  if (!source["nodes"].isNull()) {
    JsonArrayConst nodes = source["nodes"].as<JsonArrayConst>();
    if (nodes.isNull() || nodes.size() > AppConfig::kMaxNodes) {
      error = "Too many nodes (max 8)";
      return false;
    }

    next.nodeCount = 0;
    for (JsonVariantConst item : nodes) {
      NodeConfig node;
      node.name = String(item["name"] | "");
      node.ip = String(item["ip"] | "");
      node.user = String(item["user"] | "station");
      node.insideLabel = String(item["insideLabel"] | "Inside");
      node.outsideLabel = String(item["outsideLabel"] | "Outside");
      node.enabled = item["enabled"] | true;

      const String password = item["password"] | "";
      if (password.isEmpty() && next.nodeCount < settings.nodeCount &&
          settings.nodes[next.nodeCount].ip == node.ip) {
        node.password = settings.nodes[next.nodeCount].password;
      } else {
        node.password = password;
      }

      if (!printable(node.name, 16) ||
          !printable(node.insideLabel, 14) ||
          !printable(node.outsideLabel, 14) ||
          !printable(node.user, 20) ||
          !printable(node.password, 64, true) || !localHost(node.ip)) {
        error = "Invalid node entry; use private LAN IPv4 and short names";
        return false;
      }
      next.nodes[next.nodeCount++] = node;
    }
  }

  settings = next;
  if (!save()) {
    error = "Could not save settings";
    return false;
  }
  return true;
}
}  // namespace SettingsStore
