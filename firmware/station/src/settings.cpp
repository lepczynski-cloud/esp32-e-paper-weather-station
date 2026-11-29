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
String randomNumericPin(const size_t length) {
  String result;
  result.reserve(length);
  for (size_t i = 0; i < length; ++i) {
    result += char('0' + (esp_random() % 10));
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

bool validIdentifier(const String& value, const size_t maxLength,
                     const bool allowEmpty = false) {
  if (value.isEmpty()) return allowEmpty;
  if (value.length() > maxLength) return false;
  for (size_t i = 0; i < value.length(); ++i) {
    const char c = value[i];
    if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
          (c >= '0' && c <= '9') || c == '-')) {
      return false;
    }
  }
  return true;
}

bool validHost(const String& value) {
  if (value.isEmpty() || value.length() > 96 || value.startsWith("http://") ||
      value.startsWith("https://") || value.indexOf('/') >= 0 ||
      value.indexOf(' ') >= 0) {
    return false;
  }
  for (size_t i = 0; i < value.length(); ++i) {
    const char c = value[i];
    if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
          (c >= '0' && c <= '9') || c == '.' || c == '-' || c == '_')) {
      return false;
    }
  }
  return true;
}

bool validSecret(const String& value) {
  if (value.length() != 64) return false;
  for (size_t i = 0; i < value.length(); ++i) {
    const char c = value[i];
    if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') ||
          (c >= 'A' && c <= 'F'))) {
      return false;
    }
  }
  return true;
}

String existingSecret(const String& id, const String& host,
                      const uint8_t preferredIndex) {
  if (preferredIndex < settings.nodeCount) {
    const NodeConfig& candidate = settings.nodes[preferredIndex];
    if ((!id.isEmpty() && candidate.id == id) ||
        (!host.isEmpty() && candidate.host == host)) {
      return candidate.secret;
    }
  }
  for (uint8_t i = 0; i < settings.nodeCount; ++i) {
    const NodeConfig& candidate = settings.nodes[i];
    if ((!id.isEmpty() && candidate.id == id) ||
        (!host.isEmpty() && candidate.host == host)) {
      return candidate.secret;
    }
  }
  return String();
}

void loadNode(JsonVariantConst item, NodeConfig& node) {
  node.id = String(item["id"] | "");
  node.name = String(item["name"] | "Node");
  node.host = item["host"].isNull() ? String(item["ip"] | "")
                                      : item["host"].as<String>();
  node.secret = String(item["secret"] | "");
  node.insideLabel = String(item["insideLabel"] | "Inside");
  node.outsideLabel = String(item["outsideLabel"] | "Outside");
  node.enabled = item["enabled"] | true;
}

bool loadSettingsText(const String& text, int& schema) {
  if (text.isEmpty()) return false;
  JsonDocument data;
  if (deserializeJson(data, text)) return false;

  settings = StationSettings();
  schema = data["schema"] | 0;
  settings.ssid = String(data["ssid"] | "");
  settings.wifiPassword = String(data["wifiPassword"] | "");
  settings.apPassword = String(data["apPassword"] | "");
  settings.adminPassword = String(data["adminPassword"] | "");
  settings.city = String(data["city"] | "Poznan");
  settings.timezone = String(data["timezone"] | AppConfig::kTimeZone);
  settings.latitude = data["latitude"] | 52.4064f;
  settings.longitude = data["longitude"] | 16.9252f;
  settings.weatherMinutes = data["weatherMinutes"] | 60;
  settings.sensorMinutes = data["sensorMinutes"] | 15;
  settings.galleryMinutes = data["galleryMinutes"] | 30;
  settings.bootGallery = data["bootGallery"] | false;

  JsonArrayConst nodes = data["nodes"].as<JsonArrayConst>();
  for (JsonVariantConst item : nodes) {
    if (settings.nodeCount >= AppConfig::kMaxNodes) break;
    loadNode(item, settings.nodes[settings.nodeCount++]);
  }
  return true;
}

bool sanitizeLoadedSettings() {
  bool changed = false;
  const auto resetString = [&](String& value, const String& fallback,
                               const size_t maxLength,
                               const bool allowEmpty) {
    if (!printable(value, maxLength, allowEmpty)) {
      value = fallback;
      changed = true;
    }
  };

  resetString(settings.ssid, "", 32, true);
  resetString(settings.wifiPassword, "", 63, true);
  resetString(settings.apPassword, "", 63, true);
  resetString(settings.city, "Poznan", 30, false);
  resetString(settings.timezone, AppConfig::kTimeZone, 72, false);
  resetString(settings.adminPassword, "admin", 64, true);

  if (!isfinite(settings.latitude) || settings.latitude < -90 ||
      settings.latitude > 90) {
    settings.latitude = 52.4064f;
    changed = true;
  }
  if (!isfinite(settings.longitude) || settings.longitude < -180 ||
      settings.longitude > 180) {
    settings.longitude = 16.9252f;
    changed = true;
  }
  if (settings.weatherMinutes < 10 || settings.weatherMinutes > 1440) {
    settings.weatherMinutes = 60;
    changed = true;
  }
  if (settings.sensorMinutes < 1 || settings.sensorMinutes > 1440) {
    settings.sensorMinutes = 15;
    changed = true;
  }
  if (settings.galleryMinutes < 5 || settings.galleryMinutes > 1440) {
    settings.galleryMinutes = 30;
    changed = true;
  }

  for (uint8_t i = 0; i < settings.nodeCount; ++i) {
    NodeConfig& node = settings.nodes[i];
    if (!printable(node.name, 24)) {
      node.name = String("Node ") + String(i + 1);
      changed = true;
    }
    if (!printable(node.insideLabel, 24)) {
      node.insideLabel = "Inside";
      changed = true;
    }
    if (!printable(node.outsideLabel, 24)) {
      node.outsideLabel = "Outside";
      changed = true;
    }
    if (node.enabled &&
        (!validIdentifier(node.id, 24) || !validHost(node.host) ||
         !validSecret(node.secret))) {
      // Preserve the entry for repair in the UI, but never let a malformed
      // legacy node block station startup after a firmware update.
      node.enabled = false;
      changed = true;
    }
  }
  return changed;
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

String hostname() {
  String value = String("weather-station-") + deviceId();
  value.toLowerCase();
  return value;
}

bool adminPasswordIsDefault() { return settings.adminPassword == "admin"; }

void begin() {
  settings = StationSettings();
  String primary;
  String backup;
  Preferences store;
  if (store.begin("ws-settings", true)) {
    primary = store.getString("json", "");
    backup = store.getString("backup", "");
    store.end();
  }

  int schema = 0;
  bool loaded = loadSettingsText(primary, schema);
  bool recoveredFromBackup = false;
  if (!loaded && !backup.isEmpty()) {
    loaded = loadSettingsText(backup, schema);
    recoveredFromBackup = loaded;
  }
  if (!loaded) settings = StationSettings();

  bool generated = sanitizeLoadedSettings();
  if (settings.apPassword.length() < 8) {
    // The fallback hotspot is temporary. A per-device eight-digit PIN is
    // easier to enter on a phone than a long random password.
    settings.apPassword = randomNumericPin(8);
    generated = true;
  }
  if (settings.adminPassword.isEmpty()) {
    // The default value cannot remotely unlock the station after setup.
    // Physical confirmation is the normal administration method.
    settings.adminPassword = "admin";
    generated = true;
  }
  if (settings.adminPassword == settings.apPassword) {
    settings.apPassword = randomNumericPin(8);
    generated = true;
  }

  if (recoveredFromBackup) {
    Serial.println("Recovered station settings from the NVS backup copy");
  }
  if (generated || recoveredFromBackup || schema < 4) save();
}

bool save() {
  JsonDocument doc;
  doc["schema"] = 4;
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

  JsonArray nodes = doc["nodes"].to<JsonArray>();
  for (uint8_t i = 0; i < settings.nodeCount; ++i) {
    JsonObject item = nodes.add<JsonObject>();
    const NodeConfig& node = settings.nodes[i];
    item["id"] = node.id;
    item["name"] = node.name;
    item["host"] = node.host;
    item["secret"] = node.secret;
    item["insideLabel"] = node.insideLabel;
    item["outsideLabel"] = node.outsideLabel;
    item["enabled"] = node.enabled;
  }

  String result;
  serializeJson(doc, result);
  if (result.length() > 7500) return false;

  Preferences store;
  if (!store.begin("ws-settings", false)) return false;
  const String previous = store.getString("json", "");
  if (!previous.isEmpty() && previous != result) {
    JsonDocument previousDocument;
    if (!deserializeJson(previousDocument, previous) &&
        previousDocument.is<JsonObject>()) {
      store.putString("backup", previous);
    }
  }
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
  doc["hostname"] = hostname() + ".local";
  doc["portalUser"] = ProjectInfo::kPortalUser;
  doc["ssid"] = settings.ssid;
  doc["hasWifiPassword"] = !settings.wifiPassword.isEmpty();
  doc["hasApPassword"] = !settings.apPassword.isEmpty();
  doc["hasAdminPassword"] = !settings.adminPassword.isEmpty();
  doc["adminPasswordDefault"] = adminPasswordIsDefault();
  doc["city"] = settings.city;
  doc["timezone"] = settings.timezone;
  doc["latitude"] = settings.latitude;
  doc["longitude"] = settings.longitude;
  doc["weatherMinutes"] = settings.weatherMinutes;
  doc["sensorMinutes"] = settings.sensorMinutes;
  doc["galleryMinutes"] = settings.galleryMinutes;
  doc["bootGallery"] = settings.bootGallery;
  doc["ip"] = WiFi.localIP().toString();

  JsonArray nodes = doc["nodes"].to<JsonArray>();
  for (uint8_t i = 0; i < settings.nodeCount; ++i) {
    const NodeConfig& node = settings.nodes[i];
    JsonObject item = nodes.add<JsonObject>();
    item["id"] = node.id;
    item["name"] = node.name;
    item["host"] = node.host;
    item["hasSecret"] = validSecret(node.secret);
    item["insideLabel"] = node.insideLabel;
    item["outsideLabel"] = node.outsideLabel;
    item["enabled"] = node.enabled;
    item["pairingRequired"] = node.enabled &&
                              (!validIdentifier(node.id, 24) ||
                               !validHost(node.host) ||
                               !validSecret(node.secret));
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
    if (!printable(apPassword, 63) || apPassword.length() < 8) {
      error = "Setup Wi-Fi password must be at least 8 characters";
      return false;
    }
    next.apPassword = apPassword;
  }

  const String adminPassword = source["adminPassword"] | "";
  if (!adminPassword.isEmpty()) {
    if (!printable(adminPassword, 64) || adminPassword.length() < 8) {
      error = "Admin password must be at least 8 characters";
      return false;
    }
    next.adminPassword = adminPassword;
  }
  if (next.apPassword == next.adminPassword) {
    error = "Setup Wi-Fi and admin passwords must be different";
    return false;
  }

  if (!source["latitude"].isNull()) next.latitude = source["latitude"].as<float>();
  if (!source["longitude"].isNull()) next.longitude = source["longitude"].as<float>();
  if (!isfinite(next.latitude) || next.latitude < -90 || next.latitude > 90 ||
      !isfinite(next.longitude) || next.longitude < -180 || next.longitude > 180) {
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
  if (next.weatherMinutes < 10 || next.weatherMinutes > 1440 ||
      next.sensorMinutes < 1 || next.sensorMinutes > 1440 ||
      next.galleryMinutes < 5 || next.galleryMinutes > 1440) {
    error = "Refresh intervals are outside the allowed range";
    return false;
  }

  if (!source["bootGallery"].isNull()) {
    next.bootGallery = source["bootGallery"].as<bool>();
  }

  if (!source["nodes"].isNull()) {
    if (!source["nodes"].is<JsonArrayConst>()) {
      error = "Invalid node list";
      return false;
    }
    const JsonArrayConst nodes = source["nodes"].as<JsonArrayConst>();
    if (nodes.size() > AppConfig::kMaxNodes) {
      error = "Invalid node list";
      return false;
    }
    next.nodeCount = 0;
    uint8_t sourceIndex = 0;
    for (JsonVariantConst item : nodes) {
      NodeConfig node;
      node.id = String(item["id"] | "");
      node.name = String(item["name"] | "Node");
      node.host = String(item["host"] | "");
      node.insideLabel = String(item["insideLabel"] | "Inside");
      node.outsideLabel = String(item["outsideLabel"] | "Outside");
      node.enabled = item["enabled"] | true;
      node.secret = String(item["secret"] | "");
      if (node.secret.isEmpty()) {
        node.secret = existingSecret(node.id, node.host, sourceIndex);
      }

      if (!printable(node.name, 24) || !printable(node.insideLabel, 24) ||
          !printable(node.outsideLabel, 24)) {
        error = "Invalid node name or sensor label";
        return false;
      }
      if (node.enabled &&
          (!validIdentifier(node.id, 24) || !validHost(node.host) ||
           !validSecret(node.secret))) {
        error = String("Node '") + node.name +
                "' requires a valid imported profile (ID, host and secret)";
        return false;
      }
      next.nodes[next.nodeCount++] = node;
      ++sourceIndex;
    }
  }

  settings = next;
  if (!save()) {
    error = "Could not save settings to NVS";
    return false;
  }
  return true;
}
}  // namespace SettingsStore
