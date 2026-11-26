// SPDX-License-Identifier: GPL-3.0-only
#include <Arduino.h>
#include <WiFi.h>
#include <time.h>
#include "app_config.h"
#include "board_pins.h"
#include "display_ui.h"
#include "gallery.h"
#include "local_sensor.h"
#include "node_client.h"
#include "portal.h"
#include "settings.h"
#include "weather_cache.h"
#include "weather_service.h"

namespace {
WeatherSnapshot weather {};
SensorReading local = SensorData::invalidReading();
String lastConnectedIp;
bool galleryMode = false;
bool infoMode = false;
int imageIndex = 0;
uint8_t sensorPage = 0;
uint32_t nextWeather = 0, nextSensors = 0, nextPhoto = 0;
bool isUpdating = false;

constexpr uint32_t kHoldApMs = 2500;
struct Button {
  explicit Button(uint8_t gpio) : pin(gpio) {}
  uint8_t pin;
  bool stableHigh = true;
  bool rawHigh = true;
  uint32_t rawChanged = 0;
  uint32_t downAt = 0;
  bool holdFired = false;
};
// Explicit constructors keep button initialization compatible with gnu++11.
Button buttons[] = {Button(ButtonPins::kWeather), Button(ButtonPins::kGallery),
                    Button(ButtonPins::kInfo), Button(ButtonPins::kPrevious),
                    Button(ButtonPins::kNext)};

bool connectWifi() {
  if (WiFi.status() == WL_CONNECTED) return true;
  if (SettingsStore::settings.ssid.isEmpty()) return false;
  WiFi.setHostname("epaper-weather-station");
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(false);
  WiFi.begin(SettingsStore::settings.ssid.c_str(), SettingsStore::settings.wifiPassword.c_str());
  const uint32_t start = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - start < AppConfig::kWifiConnectTimeoutMs)
    delay(200);
  if (WiFi.status() == WL_CONNECTED) {
    WiFi.setSleep(true);
    lastConnectedIp = WiFi.localIP().toString();
    Serial.printf("Weather station IP: %s (RSSI %d)\n", lastConnectedIp.c_str(), WiFi.RSSI());
    return true;
  }
  Serial.println("Wi-Fi unavailable; keeping last valid forecast if present");
  return false;
}
void syncTimeIfNeeded() {
  static bool synced = false;
  static uint32_t lastSync = 0;
  if (synced && millis() - lastSync < 86400000UL) return;
  configTzTime(SettingsStore::settings.timezone.c_str(), AppConfig::kNtpServer1, AppConfig::kNtpServer2);
  struct tm current {};
  const uint32_t start = millis();
  while (!getLocalTime(&current, 250) && millis() - start < AppConfig::kTimeSyncTimeoutMs) delay(80);
  if (time(nullptr) > 1000000000) { synced = true; lastSync = millis(); }
}
void closeWifi() {
  if (Portal::active() || SettingsStore::settings.wifiAlwaysOn) return;
  WiFi.disconnect(true, false);
  WiFi.mode(WIFI_OFF);
  Serial.println("Weather station Wi-Fi OFF until next update");
}
void showInfo() {
  if (Portal::active()) return;
  DisplayUi::renderInfo(lastConnectedIp, millis() / 60000UL);
}
void showGallery() {
  const int count = Gallery::count();
  if (count < 1) { Serial.println("Gallery is empty. Add images in the local portal."); return; }
  imageIndex = ((imageIndex % count) + count) % count;
  uint8_t* bitmap = static_cast<uint8_t*>(ps_malloc(Gallery::kPayloadBytes));
  if (!bitmap) bitmap = static_cast<uint8_t*>(malloc(Gallery::kPayloadBytes));
  if (bitmap && Gallery::load(imageIndex, bitmap, Gallery::kPayloadBytes))
    DisplayUi::renderGallery(bitmap);
  else Serial.println("Failed to load gallery image");
  free(bitmap);
  nextPhoto = millis() + uint32_t(SettingsStore::settings.galleryMinutes) * 60000UL;
}
void showWeather() {
  if (!Portal::active() && !galleryMode && !infoMode)
    DisplayUi::render(weather, local, sensorPage);
}
void refresh(bool weatherDue, bool sensorsDue) {
  if (isUpdating || Portal::needsSetup() || Portal::active()) return;
  isUpdating = true;
  if (sensorsDue) {
    const SensorReading sample = LocalSensor::readWithRetries();
    local = sample.valid ? sample : SensorData::invalidReading();
  }
  const bool online = connectWifi();
  if (online) {
    syncTimeIfNeeded();
    if (weatherDue) {
      WeatherSnapshot fetched;
      String error;
      if (WeatherService::fetch(fetched, error)) {
        weather = fetched;
        WeatherCache::save(weather);
      } else Serial.println(String("Weather update failed: ") + error);
    }
    if (sensorsDue) NodeClient::refresh();
  } else if (sensorsDue) {
    // Keep configured slots visible with a missing-data indicator.
    NodeClient::refreshOffline();
  }
  if (weatherDue) nextWeather = millis() + uint32_t(SettingsStore::settings.weatherMinutes) * 60000UL;
  if (sensorsDue) nextSensors = millis() + uint32_t(SettingsStore::settings.sensorMinutes) * 60000UL;
  closeWifi();
  showWeather();
  isUpdating = false;
}
void onButtonPress(int index) {
  if (Portal::needsSetup()) return;
  switch (index) {
    case 0: // MENU: go back to weather, force weather + sensors refresh.
      galleryMode = false;
      infoMode = false;
      Portal::stopWindow();
      refresh(true, true);
      break;
    case 1: // EXIT: enter gallery or advance to the next picture.
      infoMode = false;
      if (!galleryMode) { galleryMode = true; imageIndex = 0; }
      else ++imageIndex;
      Portal::stopWindow();
      showGallery();
      break;
    case 2: // Short rotary click: device & project information, not settings.
      infoMode = !infoMode;
      if (infoMode) showInfo();
      else if (galleryMode) showGallery();
      else showWeather();
      break;
    case 3:
    case 4:
      if (Portal::active()) break;
      if (galleryMode) {
        imageIndex += index == 3 ? -1 : 1;
        infoMode = false;
        showGallery();
      } else {
        const uint8_t pages = (NodeClient::readingCount + 2) / 3;
        if (pages > 0) {
          sensorPage = (sensorPage + (index == 3 ? pages - 1 : 1)) % pages;
          infoMode = false;
          showWeather();
        }
      }
      break;
  }
}
void pollButtons() {
  for (int index = 0; index < 5; ++index) {
    Button& b = buttons[index];
    const uint32_t now = millis();
    const bool high = digitalRead(b.pin) == HIGH;
    if (high != b.rawHigh) { b.rawHigh = high; b.rawChanged = now; }
    if (now - b.rawChanged >= 55 && b.stableHigh != b.rawHigh) {
      b.stableHigh = b.rawHigh;
      if (!high) {
        b.downAt = now;
        b.holdFired = false;
        if (index != 2) onButtonPress(index);
      } else if (index == 2 && !b.holdFired) {
        onButtonPress(index);
      }
    }
    if (index == 2 && !b.stableHigh && !b.holdFired &&
        now - b.downAt >= kHoldApMs) {
      b.holdFired = true;
      infoMode = false;
      Portal::enableWindow(); // AP only on explicit 2.5 s hold or first setup.
    }
  }
}
} // namespace

void setup() {
  Serial.begin(115200);
  delay(400);
  Serial.println("ESP32-S3 E-Paper Weather Station v4.2");
  SettingsStore::begin();
  setenv("TZ", SettingsStore::settings.timezone.c_str(), 1);
  tzset();
  Gallery::begin();
  WeatherService::reset(weather);
  if (WeatherCache::load(weather))
    snprintf(weather.city, sizeof(weather.city), "%s", SettingsStore::settings.city.c_str());
  LocalSensor::begin();
  DisplayUi::begin();
  for (auto& b : buttons) {
    pinMode(b.pin, INPUT_PULLUP);
    b.stableHigh = b.rawHigh = digitalRead(b.pin) == HIGH;
  }
  NodeClient::refreshOffline();
  Portal::begin();
  if (Portal::needsSetup()) { Portal::enableWindow(); return; }
  galleryMode = SettingsStore::settings.bootGallery;
  delay(AppConfig::kDhtStartupDelayMs);
  if (galleryMode) showGallery();
  else refresh(true, true);
}
void loop() {
  const bool wasActive = Portal::active();
  Portal::loop();
  if (wasActive && !Portal::active()) {
    if (galleryMode) showGallery();
    else if (infoMode) showInfo();
    else showWeather();
  }
  pollButtons();
  if (!Portal::needsSetup() && !Portal::active()) {
    const uint32_t now = millis();
    const bool dueWeather = (int32_t)(now - nextWeather) >= 0;
    const bool dueSensors = (int32_t)(now - nextSensors) >= 0;
    if (!galleryMode && (dueWeather || dueSensors) && !isUpdating)
      refresh(dueWeather, dueSensors);
    if (galleryMode && (int32_t)(now - nextPhoto) >= 0) { ++imageIndex; showGallery(); }
  }
  delay(20);
}
