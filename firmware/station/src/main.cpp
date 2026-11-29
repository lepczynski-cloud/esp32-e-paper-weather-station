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
#include "project_info.h"
#include "runtime_state.h"
#include "settings.h"
#include "weather_cache.h"
#include "weather_service.h"

namespace {
uint32_t nextWeather = 0;
uint32_t nextSensors = 0;
uint32_t nextPhoto = 0;
uint32_t nextWifiAttempt = 0;

constexpr uint32_t kPhysicalUnlockMs = 3000;
constexpr uint32_t kDebounceMs = 55;

struct Button {
  explicit Button(const uint8_t gpio) : pin(gpio) {}
  uint8_t pin;
  bool stableHigh = true;
  bool rawHigh = true;
  uint32_t rawChanged = 0;
  uint32_t downAt = 0;
  bool holdFired = false;
};

Button buttons[] = {
    Button(ButtonPins::kWeather), Button(ButtonPins::kGallery),
    Button(ButtonPins::kInfo), Button(ButtonPins::kPrevious),
    Button(ButtonPins::kNext)};

bool comboTouched = false;
bool comboUnlocked = false;
uint32_t comboStartedAt = 0;

void pollButtons();

void serviceUiDuringBlockingWork() {
  Portal::loop();
  pollButtons();
}

bool connectWifi(const bool showFallbackScreen = false) {
  if (SettingsStore::settings.ssid.isEmpty()) {
    RuntimeState::lastError = "Home Wi-Fi is not configured";
    Portal::enableFallback(showFallbackScreen);
    return false;
  }

  if (WiFi.status() == WL_CONNECTED) {
    RuntimeState::lastConnectedIp = WiFi.localIP().toString();
    Portal::onStationConnected();
    return true;
  }

  WiFi.setHostname(SettingsStore::hostname().c_str());
  WiFi.mode(Portal::active() ? WIFI_AP_STA : WIFI_STA);
  WiFi.setAutoReconnect(false);
  WiFi.begin(SettingsStore::settings.ssid.c_str(),
             SettingsStore::settings.wifiPassword.c_str());

  const uint32_t startedAt = millis();
  while (WiFi.status() != WL_CONNECTED &&
         millis() - startedAt < AppConfig::kWifiConnectTimeoutMs) {
    serviceUiDuringBlockingWork();
    delay(100);
  }

  if (WiFi.status() != WL_CONNECTED) {
    RuntimeState::lastError = "Home Wi-Fi connection failed";
    RuntimeState::lastConnectedIp = "";
    Portal::onStationDisconnected();
    Portal::enableFallback(showFallbackScreen);
    nextWifiAttempt = millis() + AppConfig::kWifiRetryIntervalMs;
    Serial.println("Home Wi-Fi unavailable; fallback AP is available");
    return false;
  }

  WiFi.setSleep(true);
  RuntimeState::lastConnectedIp = WiFi.localIP().toString();
  RuntimeState::lastError = "";
  nextWifiAttempt = millis() + AppConfig::kWifiRetryIntervalMs;
  Portal::onStationConnected();
  Serial.printf("Weather station IP: %s (RSSI %d dBm)\n",
                RuntimeState::lastConnectedIp.c_str(), WiFi.RSSI());
  Serial.printf("Management: %s\n", Portal::managementUrl().c_str());
  return true;
}

void syncTimeIfNeeded() {
  static bool synced = false;
  static uint32_t lastSync = 0;
  if (synced && millis() - lastSync < 86400000UL) return;

  configTzTime(SettingsStore::settings.timezone.c_str(),
               AppConfig::kNtpServer1, AppConfig::kNtpServer2);
  struct tm current {};
  const uint32_t startedAt = millis();
  while (!getLocalTime(&current, 250) &&
         millis() - startedAt < AppConfig::kTimeSyncTimeoutMs) {
    serviceUiDuringBlockingWork();
    delay(50);
  }
  if (time(nullptr) > 1000000000) {
    synced = true;
    lastSync = millis();
  }
}

void showInfo() {
  DisplayUi::renderInfo(RuntimeState::lastConnectedIp,
                        SettingsStore::hostname() + ".local",
                        Portal::managementUrl(), millis() / 60000UL,
                        Portal::active());
}

void showGallery() {
  const int count = Gallery::count();
  if (count < 1) {
    RuntimeState::lastError = "Gallery is empty";
    Serial.println("Gallery is empty");
    return;
  }

  RuntimeState::imageIndex =
      ((RuntimeState::imageIndex % count) + count) % count;
  uint8_t* bitmap =
      static_cast<uint8_t*>(ps_malloc(Gallery::kPayloadBytes));
  if (bitmap == nullptr) {
    bitmap = static_cast<uint8_t*>(malloc(Gallery::kPayloadBytes));
  }

  if (bitmap != nullptr &&
      Gallery::load(RuntimeState::imageIndex, bitmap,
                    Gallery::kPayloadBytes)) {
    DisplayUi::renderGallery(bitmap);
    RuntimeState::lastError = "";
  } else {
    RuntimeState::lastError = "Could not load gallery image";
    Serial.println(RuntimeState::lastError);
  }
  free(bitmap);

  nextPhoto = millis() +
              uint32_t(SettingsStore::settings.galleryMinutes) * 60000UL;
}

void showWeather() {
  DisplayUi::render(RuntimeState::weather, RuntimeState::localSensor,
                    RuntimeState::sensorPage);
}

void showCurrentMode() {
  if (RuntimeState::infoMode) {
    showInfo();
  } else if (RuntimeState::galleryMode) {
    showGallery();
  } else {
    showWeather();
  }
}

void refresh(const bool weatherDue, const bool sensorsDue) {
  if (RuntimeState::isUpdating) return;
  RuntimeState::isUpdating = true;

  if (sensorsDue) {
    const SensorReading sample = LocalSensor::readWithRetries();
    RuntimeState::localSensor =
        sample.valid ? sample : SensorData::invalidReading();
  }

  const bool online = connectWifi(false);
  if (online) {
    syncTimeIfNeeded();
    if (weatherDue) {
      WeatherSnapshot fetched;
      String error;
      if (WeatherService::fetch(fetched, error)) {
        RuntimeState::weather = fetched;
        WeatherCache::save(RuntimeState::weather);
        RuntimeState::lastError = "";
      } else {
        RuntimeState::lastError = String("Weather update failed: ") + error;
        Serial.println(RuntimeState::lastError);
      }
    }
    if (sensorsDue) NodeClient::refresh();
  } else if (sensorsDue) {
    NodeClient::refreshOffline();
  }

  if (weatherDue) {
    nextWeather = millis() +
                  uint32_t(SettingsStore::settings.weatherMinutes) * 60000UL;
  }
  if (sensorsDue) {
    nextSensors = millis() +
                  uint32_t(SettingsStore::settings.sensorMinutes) * 60000UL;
  }

  RuntimeState::lastRefreshCompletedMs = millis();
  RuntimeState::isUpdating = false;

  // Data refresh is independent of the visible screen. Gallery and info modes
  // remain selected while their dashboard data is updated in the background.
  if (!RuntimeState::galleryMode && !RuntimeState::infoMode) showWeather();
}

void switchToWeather(const bool forceRefresh) {
  RuntimeState::galleryMode = false;
  RuntimeState::infoMode = false;
  if (forceRefresh) refresh(true, true);
  else showWeather();
}

void switchToGallery(const bool advance) {
  RuntimeState::infoMode = false;
  if (!RuntimeState::galleryMode) {
    RuntimeState::galleryMode = true;
    RuntimeState::imageIndex = 0;
  } else if (advance) {
    ++RuntimeState::imageIndex;
  }
  showGallery();
}

void toggleInfo() {
  RuntimeState::infoMode = !RuntimeState::infoMode;
  if (RuntimeState::infoMode) showInfo();
  else if (RuntimeState::galleryMode) showGallery();
  else showWeather();
}

void changeSelection(const int direction) {
  RuntimeState::infoMode = false;
  if (RuntimeState::galleryMode) {
    RuntimeState::imageIndex += direction;
    showGallery();
    return;
  }

  const uint8_t pages = (NodeClient::readingCount + 3) / 4;
  if (pages == 0) return;
  if (direction < 0) {
    RuntimeState::sensorPage =
        (RuntimeState::sensorPage + pages - 1) % pages;
  } else {
    RuntimeState::sensorPage = (RuntimeState::sensorPage + 1) % pages;
  }
  showWeather();
}

void onButtonPress(const int index) {
  switch (index) {
    case 0:
      switchToWeather(true);
      break;
    case 1:
      switchToGallery(true);
      break;
    case 2:
      toggleInfo();
      break;
    case 3:
      changeSelection(-1);
      break;
    case 4:
      changeSelection(1);
      break;
    default:
      break;
  }
}

void pollButtons() {
  const uint32_t now = millis();
  for (int index = 0; index < 5; ++index) {
    Button& button = buttons[index];
    const bool high = digitalRead(button.pin) == HIGH;

    if (high != button.rawHigh) {
      button.rawHigh = high;
      button.rawChanged = now;
    }

    const uint32_t debounceMs = index >= 3 ? 18 : kDebounceMs;
    if (now - button.rawChanged >= debounceMs &&
        button.stableHigh != button.rawHigh) {
      button.stableHigh = button.rawHigh;
      if (!high) {
        button.downAt = now;
        button.holdFired = false;
        // Rotary direction contacts are short pulses, so handle them on press.
        if (index >= 3) onButtonPress(index);
      } else if (index <= 2 && !button.holdFired) {
        // MENU and EXIT are handled on release so a simultaneous hold can be
        // reserved for physical administration without first changing modes.
        if (index == 2 || !comboTouched) onButtonPress(index);
      }
    }
  }

  const bool bothDown = !buttons[0].stableHigh && !buttons[1].stableHigh;
  if (bothDown) {
    if (!comboTouched) {
      comboTouched = true;
      comboUnlocked = false;
      comboStartedAt = now;
    }
    if (!comboUnlocked && now - comboStartedAt >= kPhysicalUnlockMs) {
      comboUnlocked = true;
      buttons[0].holdFired = true;
      buttons[1].holdFired = true;
      RuntimeState::infoMode = true;
      Portal::confirmPhysicalUnlock();
      if (!Portal::active()) showInfo();
      Serial.println("MENU + EXIT physical confirmation detected");
    }
  } else if (comboTouched && buttons[0].stableHigh &&
             buttons[1].stableHigh) {
    comboTouched = false;
    comboUnlocked = false;
    comboStartedAt = 0;
  }
}

void processPortalAction() {
  switch (Portal::takeAction()) {
    case Portal::Action::kRefresh:
      // A phone refresh updates data but does not force the e-paper out of
      // gallery mode.
      refresh(true, true);
      break;
    case Portal::Action::kShowWeather:
      switchToWeather(false);
      break;
    case Portal::Action::kShowGallery:
      switchToGallery(false);
      break;
    case Portal::Action::kNextImage:
      switchToGallery(true);
      break;
    case Portal::Action::kPreviousImage:
      if (!RuntimeState::galleryMode) {
        RuntimeState::galleryMode = true;
        RuntimeState::infoMode = false;
      }
      --RuntimeState::imageIndex;
      showGallery();
      break;
    case Portal::Action::kShowInfo:
      RuntimeState::infoMode = true;
      showInfo();
      break;
    case Portal::Action::kNone:
    default:
      break;
  }
}
}  // namespace

void setup() {
  Serial.begin(115200);
  delay(400);
  Serial.printf("ESP32-S3 E-Paper Weather Station v%s\n",
                ProjectInfo::kVersion);

  SettingsStore::begin();
  setenv("TZ", SettingsStore::settings.timezone.c_str(), 1);
  tzset();

  Gallery::begin();
  WeatherService::reset(RuntimeState::weather);
  if (WeatherCache::load(RuntimeState::weather)) {
    snprintf(RuntimeState::weather.city, sizeof(RuntimeState::weather.city),
             "%s", SettingsStore::settings.city.c_str());
  }

  LocalSensor::begin();
  DisplayUi::begin();

  for (Button& button : buttons) {
    pinMode(button.pin, INPUT_PULLUP);
    button.stableHigh = button.rawHigh = digitalRead(button.pin) == HIGH;
  }

  NodeClient::refreshOffline();
  Portal::begin();
  LocalSensor::setServiceCallback(serviceUiDuringBlockingWork);
  NodeClient::setServiceCallback(serviceUiDuringBlockingWork);
  WeatherService::setServiceCallback(serviceUiDuringBlockingWork);

  if (Portal::needsSetup()) {
    Portal::enableFallback(true);
    return;
  }

  RuntimeState::galleryMode = SettingsStore::settings.bootGallery;
  delay(AppConfig::kDhtStartupDelayMs);
  if (RuntimeState::galleryMode) showGallery();
  else showWeather();

  // Do not block setup with network and legacy-node requests. The main loop
  // becomes responsive first, then performs the initial updates shortly after.
  const uint32_t now = millis();
  nextWifiAttempt = now;
  nextWeather = now + 1500UL;
  nextSensors = now + 3000UL;
}

void loop() {
  const bool apWasActive = Portal::active();
  Portal::loop();
  processPortalAction();
  pollButtons();

  if (apWasActive && !Portal::active()) showCurrentMode();

  const uint32_t now = millis();
  if (!Portal::needsSetup() && WiFi.status() != WL_CONNECTED &&
      !RuntimeState::isUpdating && (int32_t)(now - nextWifiAttempt) >= 0) {
    connectWifi(false);
  }

  if (RuntimeState::galleryMode && (int32_t)(now - nextPhoto) >= 0 &&
      !RuntimeState::isUpdating) {
    ++RuntimeState::imageIndex;
    showGallery();
  }

  // Weather and sensor schedules keep running in weather, gallery and info
  // modes. Only the e-paper presentation remains unchanged in gallery/info.
  if (!Portal::needsSetup() && !RuntimeState::isUpdating) {
    const bool dueWeather = (int32_t)(now - nextWeather) >= 0;
    const bool dueSensors = (int32_t)(now - nextSensors) >= 0;
    if (dueWeather || dueSensors) refresh(dueWeather, dueSensors);
  }

  delay(20);
}
