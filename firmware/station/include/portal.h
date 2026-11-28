// SPDX-License-Identifier: GPL-3.0-only
#pragma once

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
void enableWindow();
void stopWindow();
bool active();
bool needsSetup();
Action takeAction();
}  // namespace Portal
