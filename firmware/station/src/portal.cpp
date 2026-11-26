// SPDX-License-Identifier: GPL-3.0-only
#include "portal.h"
#include <Arduino.h>
#include <cstring>
#include <ArduinoJson.h>
#include <LittleFS.h>
#include <WebServer.h>
#include <WiFi.h>
#include "app_config.h"
#include "display_ui.h"
#include "gallery.h"
#include "settings.h"

namespace Portal {
namespace {
WebServer server(80);
bool running = false;
bool apMode = false;
bool initialized = false;
uint32_t openedAt = 0;
File uploading;
bool uploadValid = false;
String temporaryName;

bool authorized() {
  if (!server.authenticate("admin", SettingsStore::settings.adminPassword.c_str())) {
    server.requestAuthentication(BASIC_AUTH, "Weather Station Settings");
    return false;
  }
  return true;
}
bool guardedWrite() {
  if (!authorized()) return false;
  // Custom header blocks cross-site HTML form submissions and ordinary CORS
  // fetches, which cannot set it without a preflight (not permitted here).
  if (server.header("X-Weather-Config") != "1") {
    server.send(403, "application/json", "{\"error\":\"Missing write header\"}");
    return false;
  }
  String origin = server.header("Origin");
  if (!origin.isEmpty() && origin != "http://" + server.hostHeader()) {
    server.send(403, "application/json", "{\"error\":\"Cross-origin write blocked\"}");
    return false;
  }
  return true;
}
void sendJson(JsonDocument& document) {
  String response;
  serializeJson(document, response);
  server.sendHeader("Cache-Control", "no-store");
  server.sendHeader("X-Content-Type-Options", "nosniff");
  server.send(200, "application/json", response);
}
void sendError(int status, const String& message) {
  JsonDocument doc;
  doc["error"] = message;
  String output;
  serializeJson(doc, output);
  server.send(status, "application/json", output);
}
void handleConfigRead() {
  if (!authorized()) return;
  JsonDocument doc;
  SettingsStore::writePublicJson(doc);
  sendJson(doc);
}
void handleConfigSave() {
  if (!guardedWrite()) return;
  if (!server.hasArg("plain") || server.arg("plain").length() > 6000) {
    sendError(413, "Invalid configuration body"); return;
  }
  JsonDocument doc;
  if (deserializeJson(doc, server.arg("plain"))) {
    sendError(400, "Invalid JSON"); return;
  }
  String error;
  if (!SettingsStore::applyJson(doc.as<JsonVariantConst>(), error)) {
    sendError(422, error); return;
  }
  server.send(200, "application/json", "{\"saved\":true,\"restarting\":true}");
  delay(400);
  ESP.restart();
}
void handleGalleryList() {
  if (!authorized()) return;
  JsonDocument doc;
  JsonArray list = doc["images"].to<JsonArray>();
  for (int i = 0; i < Gallery::count(); ++i) {
    String path = Gallery::nameAt(i);
    path.replace("/gallery/", "");
    path.replace(".epd", "");
    list.add(path);
  }
  doc["maxImages"] = AppConfig::kMaxGalleryImages;
  sendJson(doc);
}
void receiveGalleryUpload() {
  HTTPUpload& upload = server.upload();
  if (upload.status == UPLOAD_FILE_START) {
    uploadValid = false;
    if (!server.authenticate("admin", SettingsStore::settings.adminPassword.c_str()) ||
        server.header("X-Weather-Config") != "1") return;
    String name = server.arg("name");
    if (!Gallery::validName(name) || Gallery::exists(name) ||
        Gallery::count() >= AppConfig::kMaxGalleryImages) return;
    temporaryName = "/gallery/.incoming.tmp";
    if (LittleFS.exists(temporaryName)) LittleFS.remove(temporaryName);
    uploading = LittleFS.open(temporaryName, "w");
    uploadValid = (bool)uploading;
  } else if (upload.status == UPLOAD_FILE_WRITE) {
    if (!uploadValid || upload.totalSize + upload.currentSize > Gallery::kFileBytes) {
      uploadValid = false;
      return;
    }
    if (uploading.write(upload.buf, upload.currentSize) != upload.currentSize)
      uploadValid = false;
  } else if (upload.status == UPLOAD_FILE_END || upload.status == UPLOAD_FILE_ABORTED) {
    if (uploading) uploading.close();
    if (upload.status != UPLOAD_FILE_END || !uploadValid ||
        !LittleFS.exists(temporaryName)) uploadValid = false;
  }
}
void completeGalleryUpload() {
  if (!guardedWrite()) { LittleFS.remove(temporaryName); return; }
  const String name = server.arg("name");
  if (!uploadValid || !Gallery::validName(name) ||
      !LittleFS.exists(temporaryName)) {
    LittleFS.remove(temporaryName); sendError(422, "Upload rejected"); return;
  }
  File file = LittleFS.open(temporaryName, "r");
  uint8_t signature[8];
  const uint8_t expected[8] = {'E','P','D','1',0x18,0x03,0x10,0x01};
  bool ok = file && file.size() == Gallery::kFileBytes &&
            file.read(signature, 8) == 8 && !memcmp(signature, expected, 8);
  file.close();
  if (!ok || Gallery::exists(name)) {
    LittleFS.remove(temporaryName); sendError(422, "Invalid 792x272 image or duplicate name"); return;
  }
  if (!LittleFS.rename(temporaryName, "/gallery/" + name + ".epd")) {
    sendError(500, "Could not store image"); return;
  }
  server.send(200, "application/json", "{\"uploaded\":true}");
}
void handleGalleryDelete() {
  if (!guardedWrite()) return;
  if (!server.hasArg("plain")) { sendError(400, "Missing body"); return; }
  JsonDocument doc;
  if (deserializeJson(doc, server.arg("plain"))) { sendError(400, "Invalid JSON"); return; }
  String name = doc["name"] | "";
  if (!Gallery::remove(name)) { sendError(404, "Image not found"); return; }
  server.send(200, "application/json", "{\"deleted\":true}");
}
void routes() {
  const char* headers[] = {"Origin", "X-Weather-Config"};
  server.collectHeaders(headers, 2);
  server.on("/", HTTP_GET, []() {
    if (!authorized()) return;
    File page = LittleFS.open("/portal.html", "r");
    if (!page) { sendError(503, "Portal filesystem unavailable"); return; }
    server.sendHeader("Cache-Control", "no-store");
    server.sendHeader("X-Frame-Options", "DENY");
    server.sendHeader("X-Content-Type-Options", "nosniff");
    server.streamFile(page, "text/html; charset=utf-8");
    page.close();
  });
  server.on("/api/config", HTTP_GET, handleConfigRead);
  server.on("/api/config", HTTP_POST, handleConfigSave);
  server.on("/api/images", HTTP_GET, handleGalleryList);
  server.on("/api/images/upload", HTTP_POST, completeGalleryUpload, receiveGalleryUpload);
  server.on("/api/images/delete", HTTP_POST, handleGalleryDelete);
  server.onNotFound([]() { server.send(404, "text/plain", "Not found"); });
}
void turnOnAp() {
  WiFi.mode(WIFI_AP);
  const String ssid = SettingsStore::setupSSID();
  WiFi.softAP(ssid.c_str(), SettingsStore::settings.adminPassword.c_str());
  apMode = true;
  Serial.println(String("Setup SSID: ") + ssid);
  Serial.println(String("Setup Wi-Fi password: ") + SettingsStore::settings.adminPassword);
  Serial.println("Device portal: http://192.168.4.1 (username admin)");
  DisplayUi::renderSetup(ssid, SettingsStore::settings.adminPassword, "192.168.4.1");
}
}

bool needsSetup() { return SettingsStore::settings.ssid.isEmpty(); }
void begin() { if (!initialized) { routes(); initialized = true; } }
void enableWindow() {
  if (running) { openedAt = millis(); return; }
  begin();
  // A local WPA2 AP is opened only during first-run setup or when the rotary
  // button is deliberately held for 2.5 seconds. No permanent config AP.
  WiFi.disconnect(true, false);
  WiFi.mode(WIFI_OFF);
  turnOnAp();
  server.begin();
  running = true;
  openedAt = millis();
}
void stopWindow() {
  if (!running || needsSetup()) return;  // Keep first-run setup available.
  server.stop(); running = false;
  if (apMode) WiFi.softAPdisconnect(true);
  WiFi.disconnect(true, false);
  WiFi.mode(WIFI_OFF);
}
void loop() {
  if (!running) return;
  server.handleClient();
  if (!needsSetup() && millis() - openedAt >= AppConfig::kConfigWindowMs) stopWindow();
}
bool active() { return running; }
}
