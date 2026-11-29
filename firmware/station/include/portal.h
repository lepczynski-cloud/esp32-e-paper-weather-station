// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <Arduino.h>

namespace Portal {
enum class Action {
  kNone,
  kRefresh,
  kShowWeather,
  kShowGallery,
  kNextImage,
  kPreviousImage,
  kShowInfo
};

void begin();
void loop();
void onStationConnected();
void onStationDisconnected();
void confirmPhysicalUnlock();
void enableFallback(bool showScreen);
void stopWindow();
bool active();
bool serverActive();
bool adminWindowActive();
bool needsSetup();
String managementUrl();
String hostnameUrl();
Action takeAction();
}  // namespace Portal
