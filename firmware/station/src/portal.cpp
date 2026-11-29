// SPDX-License-Identifier: GPL-3.0-only
#include "portal.h"

#include <Arduino.h>
#include <ArduinoJson.h>
#include <ESPmDNS.h>
#include <LittleFS.h>
#include <WebServer.h>
#include <WiFi.h>
#include <esp_system.h>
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
bool serverRunning = false;
bool apMode = false;
bool manualWindow = false;
bool adminWindowOpen = false;
bool initialized = false;
bool mdnsRunning = false;
uint32_t openedAt = 0;
Action pendingAction = Action::kNone;
File uploading;
bool uploadValid = false;
String temporaryName;
String physicalToken;
String physicalChallenge;
bool physicalChallengeArmed = false;
bool physicalChallengeConfirmed = false;
uint32_t physicalChallengeAt = 0;
constexpr uint32_t kPhysicalChallengeMs = 60000UL;

void touchWindow() { openedAt = millis(); }

String randomHexToken() {
  static const char digits[] = "0123456789abcdef";
  String token;
  token.reserve(64);
  for (uint8_t i = 0; i < 32; ++i) {
    const uint8_t value = static_cast<uint8_t>(esp_random());
    token += digits[(value >> 4) & 0x0F];
    token += digits[value & 0x0F];
  }
  return token;
}

void clearPhysicalChallenge() {
  physicalChallenge = "";
  physicalChallengeArmed = false;
  physicalChallengeConfirmed = false;
  physicalChallengeAt = 0;
}

bool physicalChallengeExpired() {
  return physicalChallengeArmed &&
         millis() - physicalChallengeAt >= kPhysicalChallengeMs;
}

void openAdminWindow(const bool manual) {
  manualWindow = manual;
  adminWindowOpen = true;
  physicalToken = randomHexToken();
  touchWindow();
}

bool physicalAuthorized() {
  const String supplied = server.header("X-Admin-Token");
  return (adminWindowOpen || needsSetup()) && !physicalToken.isEmpty() &&
         supplied.length() == physicalToken.length() && supplied == physicalToken;
}

bool passwordAuthorized() {
  if (SettingsStore::adminPasswordIsDefault() && !needsSetup() &&
      !adminWindowOpen) {
    return false;
  }
  return server.authenticate(ProjectInfo::kPortalUser,
                             SettingsStore::settings.adminPassword.c_str());
}

bool hasAdminCredential() {
  return physicalAuthorized() || passwordAuthorized();
}

bool validWriteRequest() {
  if (server.header("X-Weather-Config") != "1") {
    server.send(403, "application/json", "{\"error\":\"Missing write header\"}");
    return false;
  }
  const String origin = server.header("Origin");
  const String expected = String("http://") + server.hostHeader();
  if (!origin.isEmpty() && origin != expected) {
    server.send(403, "application/json",
                "{\"error\":\"Cross-origin write blocked\"}");
    return false;
  }
  return true;
}

void startServer() {
  if (serverRunning) return;
  server.begin();
  serverRunning = true;
  Serial.println("Management server started on TCP port 80");
}

void stopMdns() {
  if (!mdnsRunning) return;
  MDNS.end();
  mdnsRunning = false;
}

void startMdns() {
  if (WiFi.status() != WL_CONNECTED || mdnsRunning) return;
  const String host = SettingsStore::hostname();
  if (!MDNS.begin(host.c_str())) {
    Serial.println("mDNS could not start; use the station IP instead");
    return;
  }
  MDNS.addService("http", "tcp", 80);
  MDNS.addServiceTxt("http", "tcp", "product", "epaper-weather-station");
  MDNS.addServiceTxt("http", "tcp", "version", ProjectInfo::kVersion);
  mdnsRunning = true;
  Serial.printf("Management hostname: %s.local\n", host.c_str());
}

bool authorized() {
  if (hasAdminCredential()) return true;
  server.requestAuthentication(BASIC_AUTH, "Weather Station Administration");
  return false;
}

bool guardedWrite(const bool requirePhysicalWindow = false) {
  if (!authorized()) return false;
  if (!validWriteRequest()) return false;
  if (requirePhysicalWindow && !needsSetup() && !adminWindowOpen &&
      !passwordAuthorized()) {
    server.send(423, "application/json",
                "{\"error\":\"Use physical unlock, or sign in with a custom WEB PASS, before saving\"}");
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
      "'unsafe-inline'; img-src 'self' data: blob:; connect-src 'self' "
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
  JsonDocument document;
  document["version"] = ProjectInfo::kVersion;
  document["device"] = SettingsStore::deviceId();
  document["projectUrl"] = ProjectInfo::kProjectUrl;
  document["repositoryUrl"] = ProjectInfo::kRepositoryUrl;
  document["mode"] = RuntimeState::infoMode
                         ? "info"
                         : (RuntimeState::galleryMode ? "gallery" : "weather");
  document["updating"] = RuntimeState::isUpdating;
  document["serverActive"] = serverRunning;
  document["apActive"] = apMode;
  document["adminWindowActive"] = adminWindowOpen || needsSetup();
  document["adminPasswordDefault"] = SettingsStore::adminPasswordIsDefault();
  document["adminWindowSeconds"] =
      (adminWindowOpen && manualWindow && millis() - openedAt < AppConfig::kConfigWindowMs)
          ? (AppConfig::kConfigWindowMs - (millis() - openedAt)) / 1000UL
          : 0;
  document["apIp"] = apMode ? WiFi.softAPIP().toString() : "";
  document["stationConnected"] = WiFi.status() == WL_CONNECTED;
  document["stationIp"] = RuntimeState::lastConnectedIp;
  document["hostname"] = SettingsStore::hostname() + ".local";
  document["managementUrl"] = managementUrl();
  document["wifiRssi"] = WiFi.status() == WL_CONNECTED ? WiFi.RSSI() : 0;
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
  local["state"] = RuntimeState::localSensor.valid ? "ok" : "sensor-unavailable";

  JsonArray remote = document["remote"].to<JsonArray>();
  for (uint8_t i = 0; i < NodeClient::readingCount; ++i) {
    const NodeClient::Entry& reading = NodeClient::readings[i];
    JsonObject item = remote.add<JsonObject>();
    addReading(item, reading.name, reading.reading);
    item["node"] = reading.nodeName;
    item["state"] = reading.state;
    item["rssi"] = reading.rssiDbm;
    item["ageSeconds"] = reading.ageSeconds;
  }
  sendJson(document);
}

void handleAdminArm() {
  if (!validWriteRequest()) return;
  physicalChallenge = randomHexToken();
  physicalChallengeArmed = true;
  physicalChallengeConfirmed = false;
  physicalChallengeAt = millis();

  JsonDocument document;
  document["challenge"] = physicalChallenge;
  document["expiresInSeconds"] = kPhysicalChallengeMs / 1000UL;
  document["instruction"] =
      "Hold MENU and EXIT together for 3 seconds on the station";
  sendJson(document);
}

void handleAdminSession() {
  if (!validWriteRequest()) return;
  if (!server.hasArg("plain") || server.arg("plain").length() > 512) {
    sendError(400, "Missing physical-unlock challenge");
    return;
  }
  JsonDocument request;
  if (deserializeJson(request, server.arg("plain"))) {
    sendError(400, "Invalid physical-unlock request");
    return;
  }
  const String suppliedChallenge = request["challenge"] | "";
  if (!physicalChallengeArmed || suppliedChallenge.isEmpty() ||
      suppliedChallenge != physicalChallenge) {
    sendError(409, "Start a new physical unlock request in this browser");
    return;
  }
  if (physicalChallengeExpired()) {
    clearPhysicalChallenge();
    sendError(408, "Physical unlock request expired. Start again");
    return;
  }
  if (!physicalChallengeConfirmed || !adminWindowOpen) {
    JsonDocument document;
    document["waiting"] = true;
    document["error"] =
        "Waiting for MENU and EXIT to be held together for 3 seconds";
    sendJson(document, 423);
    return;
  }

  if (physicalToken.isEmpty()) physicalToken = randomHexToken();
  const uint32_t elapsed = millis() - openedAt;
  const uint32_t remaining =
      elapsed < AppConfig::kConfigWindowMs
          ? AppConfig::kConfigWindowMs - elapsed
          : 0;
  JsonDocument document;
  document["token"] = physicalToken;
  document["expiresInSeconds"] = remaining / 1000UL;
  document["passwordOptional"] = true;
  clearPhysicalChallenge();
  sendJson(document);
}

void handleConfigRead() {
  if (!authorized()) return;
  JsonDocument document;
  SettingsStore::writePublicJson(document);
  sendJson(document);
}

void handleConfigSave() {
  if (!guardedWrite(true)) return;
  if (!server.hasArg("plain") || server.arg("plain").length() > 8000) {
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
    if (!Gallery::filesystemAvailable() || !hasAdminCredential() ||
        server.header("X-Weather-Config") != "1") {
      return;
    }
    const String name = server.arg("name");
    if (!Gallery::validName(name) || Gallery::exists(name) ||
        Gallery::count() >= AppConfig::kMaxGalleryImages) {
      return;
    }
    temporaryName = "/gallery/.incoming.tmp";
    if (LittleFS.exists(temporaryName.c_str())) {
      LittleFS.remove(temporaryName.c_str());
    }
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
  const String type = server.arg("type");
  const String content =
      type == "project" ? ProjectInfo::kProjectUrl : managementUrl();
  constexpr uint8_t version = 5;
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
  svg.reserve(22000);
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
  const char* headers[] = {"Origin", "X-Weather-Config", "X-Admin-Token"};
  server.collectHeaders(headers, 3);

  server.on("/", HTTP_GET, []() {
    addSecurityHeaders();
    server.send_P(200, PSTR("text/html; charset=utf-8"), EmbeddedPortal::kHtml);
  });
  server.on("/api/status", HTTP_GET, handleStatus);
  server.on("/api/admin/arm", HTTP_POST, handleAdminArm);
  server.on("/api/admin/session", HTTP_POST, handleAdminSession);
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

void showSetupScreen() {
  DisplayUi::renderSetup(SettingsStore::setupSSID(),
                         SettingsStore::settings.apPassword,
                         ProjectInfo::kPortalUser,
                         SettingsStore::settings.adminPassword,
                         ProjectInfo::kSetupUrl, ProjectInfo::kProjectUrl);
}

void turnOnAp(const bool manual, const bool showScreen) {
  const bool hasHomeNetwork = !SettingsStore::settings.ssid.isEmpty();
  const bool connected = WiFi.status() == WL_CONNECTED;
  WiFi.setHostname(SettingsStore::hostname().c_str());
  WiFi.mode(hasHomeNetwork ? WIFI_AP_STA : WIFI_AP);
  const String ssid = SettingsStore::setupSSID();
  if (!WiFi.softAP(ssid.c_str(), SettingsStore::settings.apPassword.c_str())) {
    Serial.println("Could not start fallback access point");
  }
  if (hasHomeNetwork && !connected) {
    WiFi.setAutoReconnect(false);
    WiFi.begin(SettingsStore::settings.ssid.c_str(),
               SettingsStore::settings.wifiPassword.c_str());
  }
  apMode = true;
  openAdminWindow(manual);
  startServer();

  Serial.println(String("Fallback SSID: ") + ssid);
  Serial.println(String("Web username: ") + ProjectInfo::kPortalUser);
  Serial.println("Setup credentials are shown on the e-paper display only");
  Serial.println(String("Fallback URL: ") + ProjectInfo::kSetupUrl);
  if (showScreen) showSetupScreen();
}
}  // namespace

bool needsSetup() { return SettingsStore::settings.ssid.isEmpty(); }

String hostnameUrl() {
  return String("http://") + SettingsStore::hostname() + ".local/";
}

String managementUrl() {
  if (WiFi.status() == WL_CONNECTED) {
    return String("http://") + WiFi.localIP().toString() + "/";
  }
  if (apMode) return String(ProjectInfo::kSetupUrl);
  if (!RuntimeState::lastConnectedIp.isEmpty()) {
    return String("http://") + RuntimeState::lastConnectedIp + "/";
  }
  return String(ProjectInfo::kSetupUrl);
}

void begin() {
  if (initialized) return;
  routes();
  initialized = true;
}

void onStationConnected() {
  begin();
  RuntimeState::lastConnectedIp = WiFi.localIP().toString();
  startServer();
  startMdns();
  if (apMode && !manualWindow && !needsSetup()) stopWindow();
}

void onStationDisconnected() { stopMdns(); }

void confirmPhysicalUnlock() {
  begin();

  if (physicalChallengeExpired()) clearPhysicalChallenge();
  const bool waitingBrowser = physicalChallengeArmed;

  if (WiFi.status() != WL_CONNECTED && !apMode) {
    turnOnAp(true, true);
  } else if (apMode) {
    openAdminWindow(true);
    showSetupScreen();
  } else if (waitingBrowser) {
    openAdminWindow(true);
  }

  if (waitingBrowser) {
    physicalChallengeConfirmed = true;
    Serial.println(
        "Physical administration confirmed for the waiting browser session");
  } else {
    Serial.println(
        "No browser challenge is waiting. Open Settings, tap Use physical unlock, then hold MENU + EXIT again");
  }
}

void enableFallback(const bool showScreen) {
  begin();
  if (!apMode) turnOnAp(false, showScreen);
  else {
    openAdminWindow(false);
    if (showScreen) showSetupScreen();
  }
}

void stopWindow() {
  if (needsSetup()) return;
  adminWindowOpen = false;
  manualWindow = false;
  physicalToken = "";
  clearPhysicalChallenge();
  if (apMode) {
    WiFi.softAPdisconnect(true);
    apMode = false;
    if (WiFi.status() == WL_CONNECTED) WiFi.mode(WIFI_STA);
    Serial.println("Fallback access point stopped; LAN management remains active");
  } else {
    Serial.println("Administrative settings window closed");
  }
}

void loop() {
  if (serverRunning) server.handleClient();
  if (physicalChallengeExpired()) clearPhysicalChallenge();
  if (adminWindowOpen && manualWindow && !needsSetup() &&
      millis() - openedAt >= AppConfig::kConfigWindowMs) {
    stopWindow();
  }
  if (apMode && !manualWindow && !needsSetup() &&
      WiFi.status() == WL_CONNECTED) {
    stopWindow();
  }
}

bool active() { return apMode; }
bool serverActive() { return serverRunning; }
bool adminWindowActive() { return adminWindowOpen || needsSetup(); }

Action takeAction() {
  const Action action = pendingAction;
  pendingAction = Action::kNone;
  return action;
}
}  // namespace Portal
