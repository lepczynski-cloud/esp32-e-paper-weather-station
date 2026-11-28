// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <stdint.h>

namespace BoardPins {

// Elecrow CrowPanel 5.79-inch black/white e-paper board.
constexpr int8_t kEpdSck = 12;
constexpr int8_t kEpdMosi = 11;
constexpr int8_t kEpdCs = 45;
constexpr int8_t kEpdDc = 46;
constexpr int8_t kEpdReset = 47;
constexpr int8_t kEpdBusy = 48;
constexpr int8_t kEpdPower = 7;

// External DHT11 data line.
constexpr int8_t kDhtData = 8;

}  // namespace BoardPins

namespace ButtonPins {
// All controls are active low and use the ESP32 internal pull-up.
constexpr int8_t kWeather = 2;   // MENU button
constexpr int8_t kGallery = 1;   // EXIT button
constexpr int8_t kInfo = 5;      // Rotary push button
constexpr int8_t kPrevious = 6;  // Rotary PRV / up
constexpr int8_t kNext = 4;      // Rotary NEXT / down
}  // namespace ButtonPins
