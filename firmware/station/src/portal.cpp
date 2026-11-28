// SPDX-License-Identifier: GPL-3.0-only
#include "portal.h"

#include <Arduino.h>
#include <ArduinoJson.h>
#include <LittleFS.h>
#include <WebServer.h>
#include <WiFi.h>
#include <cstring>
#include <qrcode.h>

#include "app_config.h"
#include "display_ui.h"
#include "gallery.h"
#include "generated_portal.h"
#include "node_client.h"
#include "project_info.h"
#include "runtime_state.h"
#include "settings.h"

namespace Portal {
namespace {
WebServer server(80);
bool running = false;
bool apMode = false;
bool initialized = false;
uint32_t openedAt = 0;
Action pendingAction = Action::kNone;
File uploading;
bool uploadValid = false;
String temporaryName;

void touchWindow() { openedAt = millis(); }

bool authorized() {
  if (!server.authenticate(ProjectInfo::kPortalUser,
                           SettingsStore::settings.adminPassword.c_str())) {
    server.requestAuthentication(BASIC_AUTH, "Weather Station Management");
    return false;
  }
  return true;
}

bool guardedWrite() {
  if (!authorized()) return false;
  if (server.header("X-Weather-Config") != "1") {
    server.send(403, "application/json", "{\"error\":\"Missing write header\"}");
    return false;
  }
  const String origin = server.header("Origin");
  const String expected = String("http://") + server.hostHeader();
  if (!origin.isEmpty() && origin != expected) {
    server.send(403, "application/json", "{\"error\":\"Cross-origin write blocked\"}");
    return false;
  }
  return true;
}

void addSecurityHeaders() {
  server.sendHeader("Cache-Control", "no-store");
  server.sendHeader("X-Content-Type-Options", "nosniff");
  server.sendHeader("X-Frame-Options", "DENY");
  server.sendHeader("Referrer-Policy", "no-referrer");
  server.sendHeader(
      "Content-Security-Policy",
      "default-src 'self'; style-src 'self' 'unsafe-inline'; script-src 'self' "
      "'unsafe-inline'; img-src 'self' data:; connect-src 'self' "
      "https://geocoding-api.open-meteo.com");
}

void sendJson(JsonDocument& document, const int status = 200) {
  String response;
  serializeJson(document, response);
  addSecurityHeaders();
  server.send(status, "application/json", response);
}

void sendError(const int status, const String& message) {
  JsonDocument document;
  document["error"] = message;
  sendJson(document, status);
}

const char* weatherKindName(const WeatherKind kind) {
  switch (kind) {
    case WeatherKind::kMist: return "mist";
    case WeatherKind::kClouds: return "clouds";
    case WeatherKind::kThunderstorm: return "thunderstorm";
    case WeatherKind::kClear: return "clear";
    case WeatherKind::kSnow: return "snow";
    case WeatherKind::kRain: return "rain";
    case WeatherKind::kUnknown:
    default: return "unknown";
  }
}

void addReading(JsonObject object, const String& name,
                const SensorReading& reading) {
  object["name"] = name;
  object["valid"] = reading.valid && reading.fresh &&
                    isfinite(reading.temperatureC) &&
                    isfinite(reading.humidityPercent);
  if (object["valid"].as<bool>()) {
    object["temperatureC"] = reading.temperatureC;
    object["humidityPercent"] = reading.humidityPercent;
    object["updatedAt"] = static_cast<int64_t>(reading.updatedAtEpoch);
  }
}

void handleStatus() {
  if (!authorized()) return;
  JsonDocument document;
  document["version"] = ProjectInfo::kVersion;
  document["device"] = SettingsStore::deviceId();
  document["projectUrl"] = ProjectInfo::kProjectUrl;
  document["repositoryUrl"] = ProjectInfo::kRepositoryUrl;
  document["mode"] = RuntimeState::infoMode
                         ? "info"
                         : (RuntimeState::galleryMode ? "gallery" : "weather");
  document["updating"] = RuntimeState::isUpdating;
  document["portalActive"] = running;
  document["apIp"] = WiFi.softAPIP().toString();
  document["stationIp"] = RuntimeState::lastConnectedIp;
  document["uptimeSeconds"] = millis() / 1000UL;
  document["lastError"] = RuntimeState::lastError;
  document["filesystemAvailable"] = Gallery::filesystemAvailable();

  JsonObject gallery = document["gallery"].to<JsonObject>();
  gallery["count"] = Gallery::count();
  gallery["index"] = RuntimeState::imageIndex;
  String imageName = Gallery::nameAt(RuntimeState::imageIndex);
  imageName.replace("/gallery/", "");
  imageName.replace(".epd", "");
  gallery["name"] = imageName;

  const WeatherSnapshot& weather = RuntimeState::weather;
  JsonObject weatherJson = document["weather"].to<JsonObject>();
  weatherJson["valid"] = weather.currentValid;
  weatherJson["city"] = weather.city;
  weatherJson["kind"] = weatherKindName(weather.kind);
  weatherJson["temperatureC"] = weather.temperatureC;
  weatherJson["pressureHpa"] = weather.pressureHpa;
  weatherJson["aqiValid"] = weather.airQualityValid;
  weatherJson["aqi"] = weather.airQualityIndex;
  weatherJson["pm25"] = weather.pm25;
  weatherJson["pm10"] = weather.pm10;
  weatherJson["updatedAt"] = static_cast<int64_t>(weather.updatedAtEpoch);
  JsonArray forecast = weatherJson["forecast"].to<JsonArray>();
  for (uint8_t i = 0; i < AppConfig::kForecastPoints; ++i) {
    JsonObject point = forecast.add<JsonObject>();
    point["valid"] = weather.forecast[i].valid;
    point["temperatureC"] = weather.forecast[i].temperatureC;
    point["hour"] = weather.forecast[i].hour;
    point["precipitationValid"] = weather.forecast[i].precipitationValid;
    point["precipitation"] =
        weather.forecast[i].precipitationProbabilityPercent;
  }

  JsonObject local = document["local"].to<JsonObject>();
  addReading(local, "LOCAL", RuntimeState::localSensor);
  JsonArray remote = document["remote"].to<JsonArray>();
  for (uint8_t i = 0; i < NodeClient::readingCount; ++i) {
    JsonObject item = remote.add<JsonObject>();
    addReading(item, NodeClient::readings[i].name,
               NodeClient::readings[i].reading);
  }
  sendJson(document);
}

void handleConfigRead() {
  if (!authorized()) return;
  JsonDocument document;
  SettingsStore::writePublicJson(document);
  sendJson(document);
}

void handleConfigSave() {
  if (!guardedWrite()) return;
  if (!server.hasArg("plain") || server.arg("plain").length() > 6500) {
    sendError(413, "Invalid configuration body");
    return;
  }
  JsonDocument document;
  if (deserializeJson(document, server.arg("plain"))) {
    sendError(400, "Invalid JSON");
    return;
  }
  String error;
  if (!SettingsStore::applyJson(document.as<JsonVariantConst>(), error)) {
    sendError(422, error);
    return;
  }
  server.send(200, "application/json",
              "{\"saved\":true,\"restarting\":true}");
  delay(400);
  ESP.restart();
}

void handleAction() {
  if (!guardedWrite()) return;
  if (!server.hasArg("plain")) {
    sendError(400, "Missing body");
    return;
  }
  JsonDocument document;
  if (deserializeJson(document, server.arg("plain"))) {
    sendError(400, "Invalid JSON");
    return;
  }
  const String action = document["action"] | "";
  if (action == "refresh") pendingAction = Action::kRefresh;
  else if (action == "weather") pendingAction = Action::kShowWeather;
  else if (action == "gallery") pendingAction = Action::kShowGallery;
  else if (action == "next-image") pendingAction = Action::kNextImage;
  else if (action == "previous-image") pendingAction = Action::kPreviousImage;
  else if (action == "info") pendingAction = Action::kShowInfo;
  else {
    sendError(422, "Unknown action");
    return;
  }
  JsonDocument response;
  response["queued"] = true;
  response["message"] = "Action queued on the station";
  sendJson(response, 202);
}

void handleGalleryList() {
  if (!authorized()) return;
  JsonDocument document;
  JsonArray list = document["images"].to<JsonArray>();
  for (int i = 0; i < Gallery::count(); ++i) {
    String path = Gallery::nameAt(i);
    path.replace("/gallery/", "");
    path.replace(".epd", "");
    list.add(path);
  }
  document["maxImages"] = AppConfig::kMaxGalleryImages;
  document["filesystemAvailable"] = Gallery::filesystemAvailable();
  sendJson(document);
}

void receiveGalleryUpload() {
  HTTPUpload& upload = server.upload();
  if (upload.status == UPLOAD_FILE_START) {
    uploadValid = false;
    if (!Gallery::filesystemAvailable() ||
        !server.authenticate(ProjectInfo::kPortalUser,
                             SettingsStore::settings.adminPassword.c_str()) ||
        server.header("X-Weather-Config") != "1") {
      return;
    }
    const String name = server.arg("name");
    if (!Gallery::validName(name) || Gallery::exists(name) ||
        Gallery::count() >= AppConfig::kMaxGalleryImages) {
      return;
    }
    temporaryName = "/gallery/.incoming.tmp";
    if (LittleFS.exists(temporaryName.c_str())) LittleFS.remove(temporaryName.c_str());
    uploading = LittleFS.open(temporaryName.c_str(), "w");
    uploadValid = static_cast<bool>(uploading);
  } else if (upload.status == UPLOAD_FILE_WRITE) {
    if (!uploadValid || upload.totalSize > Gallery::kFileBytes) {
      uploadValid = false;
      return;
    }
    if (uploading.write(upload.buf, upload.currentSize) != upload.currentSize) {
      uploadValid = false;
    }
  } else if (upload.status == UPLOAD_FILE_END ||
             upload.status == UPLOAD_FILE_ABORTED) {
    if (uploading) uploading.close();
    if (upload.status != UPLOAD_FILE_END || !uploadValid ||
        !LittleFS.exists(temporaryName.c_str())) {
      uploadValid = false;
    }
  }
}

void completeGalleryUpload() {
  if (!guardedWrite()) {
    if (Gallery::filesystemAvailable()) LittleFS.remove(temporaryName.c_str());
    return;
  }
  const String name = server.arg("name");
  if (!Gallery::filesystemAvailable() || !uploadValid ||
      !Gallery::validName(name) || !LittleFS.exists(temporaryName.c_str())) {
    if (Gallery::filesystemAvailable()) LittleFS.remove(temporaryName.c_str());
    sendError(422, "Upload rejected");
    return;
  }

  File file = LittleFS.open(temporaryName.c_str(), "r");
  uint8_t signature[8] = {};
  const uint8_t expected[8] = {'E', 'P', 'D', '1', 0x18, 0x03, 0x10, 0x01};
  const bool valid = file && file.size() == Gallery::kFileBytes &&
                     file.read(signature, sizeof(signature)) ==
                         sizeof(signature) &&
                     !memcmp(signature, expected, sizeof(expected));
  file.close();
  if (!valid || Gallery::exists(name)) {
    LittleFS.remove(temporaryName.c_str());
    sendError(422, "Invalid 792x272 image or duplicate name");
    return;
  }
  const String targetName = "/gallery/" + name + ".epd";
  if (!LittleFS.rename(temporaryName.c_str(), targetName.c_str())) {
    sendError(500, "Could not store image");
    return;
  }
  server.send(200, "application/json", "{\"uploaded\":true}");
}

void handleGalleryDelete() {
  if (!guardedWrite()) return;
  if (!server.hasArg("plain")) {
    sendError(400, "Missing body");
    return;
  }
  JsonDocument document;
  if (deserializeJson(document, server.arg("plain"))) {
    sendError(400, "Invalid JSON");
    return;
  }
  const String name = document["name"] | "";
  if (!Gallery::remove(name)) {
    sendError(404, "Image not found or filesystem unavailable");
    return;
  }
  server.send(200, "application/json", "{\"deleted\":true}");
}

void handleGalleryRestore() {
  if (!guardedWrite()) return;
  if (!Gallery::restoreDefaults()) {
    sendError(500, "Could not restore the embedded gallery");
    return;
  }
  server.send(200, "application/json", "{\"restored\":true}");
}

void handleQr() {
  if (!authorized()) return;
  const String type = server.arg("type");
  const String content = type == "project" ? ProjectInfo::kProjectUrl
                                            : ProjectInfo::kPortalUrl;
  constexpr uint8_t version = 4;
  const uint16_t bufferSize = qrcode_getBufferSize(version);
  uint8_t* modules = static_cast<uint8_t*>(malloc(bufferSize));
  if (modules == nullptr) {
    server.send(500, "text/plain", "QR allocation failed");
    return;
  }
  QRCode code;
  if (qrcode_initText(&code, modules, version, ECC_LOW, content.c_str()) < 0) {
    free(modules);
    server.send(500, "text/plain", "QR generation failed");
    return;
  }

  const int quiet = 4;
  const int size = code.size + quiet * 2;
  String svg;
  svg.reserve(18000);
  svg += "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 ";
  svg += String(size);
  svg += " ";
  svg += String(size);
  svg += "\" shape-rendering=\"crispEdges\"><rect width=\"100%\" height=\"100%\" fill=\"white\"/><path fill=\"black\" d=\"";
  for (uint8_t y = 0; y < code.size; ++y) {
    for (uint8_t x = 0; x < code.size; ++x) {
      if (!qrcode_getModule(&code, x, y)) continue;
      svg += "M";
      svg += String(x + quiet);
      svg += " ";
      svg += String(y + quiet);
      svg += "h1v1h-1z";
    }
  }
  svg += "\"/></svg>";
  free(modules);
  addSecurityHeaders();
  server.send(200, "image/svg+xml", svg);
}

void routes() {
  const char* headers[] = {"Origin", "X-Weather-Config"};
  server.collectHeaders(headers, 2);

  server.on("/", HTTP_GET, []() {
    if (!authorized()) return;
    addSecurityHeaders();
    server.send_P(200, PSTR("text/html; charset=utf-8"),
                  EmbeddedPortal::kHtml);
  });
  server.on("/api/status", HTTP_GET, handleStatus);
  server.on("/api/config", HTTP_GET, handleConfigRead);
  server.on("/api/config", HTTP_POST, handleConfigSave);
  server.on("/api/action", HTTP_POST, handleAction);
  server.on("/api/qr", HTTP_GET, handleQr);
  server.on("/api/images", HTTP_GET, handleGalleryList);
  server.on("/api/images/upload", HTTP_POST, completeGalleryUpload,
            receiveGalleryUpload);
  server.on("/api/images/delete", HTTP_POST, handleGalleryDelete);
  server.on("/api/images/restore", HTTP_POST, handleGalleryRestore);
  server.onNotFound([]() { server.send(404, "text/plain", "Not found"); });
}

void turnOnAp() {
  const bool hasHomeNetwork = !SettingsStore::settings.ssid.isEmpty();
  WiFi.setHostname("epaper-weather-station");
  WiFi.mode(hasHomeNetwork ? WIFI_AP_STA : WIFI_AP);
  const String ssid = SettingsStore::setupSSID();
  if (!WiFi.softAP(ssid.c_str(), SettingsStore::settings.apPassword.c_str())) {
    Serial.println("Could not start setup access point");
  }
  if (hasHomeNetwork) {
    WiFi.setAutoReconnect(false);
    WiFi.begin(SettingsStore::settings.ssid.c_str(),
               SettingsStore::settings.wifiPassword.c_str());
  }
  apMode = true;

  Serial.println(String("Setup SSID: ") + ssid);
  Serial.println(String("Setup Wi-Fi password: ") +
                 SettingsStore::settings.apPassword);
  Serial.println(String("Web username: ") + ProjectInfo::kPortalUser);
  Serial.println(String("Web password: ") +
                 SettingsStore::settings.adminPassword);
  Serial.println(String("Management URL: ") + ProjectInfo::kPortalUrl);
  DisplayUi::renderSetup(ssid, SettingsStore::settings.apPassword,
                         ProjectInfo::kPortalUser,
                         SettingsStore::settings.adminPassword,
                         ProjectInfo::kPortalUrl, ProjectInfo::kProjectUrl);
}
}  // namespace

bool needsSetup() { return SettingsStore::settings.ssid.isEmpty(); }

void begin() {
  if (!initialized) {
    routes();
    initialized = true;
  }
}

void enableWindow() {
  begin();
  if (!running) {
    WiFi.disconnect(true, false);
    WiFi.mode(WIFI_OFF);
    delay(50);
    turnOnAp();
    server.begin();
    running = true;
  } else {
    DisplayUi::renderSetup(SettingsStore::setupSSID(),
                           SettingsStore::settings.apPassword,
                           ProjectInfo::kPortalUser,
                           SettingsStore::settings.adminPassword,
                           ProjectInfo::kPortalUrl,
                           ProjectInfo::kProjectUrl);
  }
  touchWindow();
}

void stopWindow() {
  if (!running || needsSetup()) return;
  server.stop();
  running = false;
  if (apMode) WiFi.softAPdisconnect(true);
  apMode = false;
  if (!SettingsStore::settings.wifiAlwaysOn) {
    WiFi.disconnect(true, false);
    WiFi.mode(WIFI_OFF);
  } else {
    WiFi.mode(WIFI_STA);
  }
}

void loop() {
  if (!running) return;
  server.handleClient();
  if (!needsSetup() && millis() - openedAt >= AppConfig::kConfigWindowMs) {
    stopWindow();
  }
}

bool active() { return running; }

Action takeAction() {
  const Action action = pendingAction;
  pendingAction = Action::kNone;
  return action;
}
}  // namespace Portal
