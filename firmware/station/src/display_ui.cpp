// SPDX-License-Identifier: GPL-3.0-only

#include "display_ui.h"

#include <Arduino.h>
#include <Fonts/FreeMono9pt7b.h>
#include <Fonts/FreeMonoBold9pt7b.h>
#include <Fonts/FreeMono12pt7b.h>
#include <Fonts/FreeMonoBold12pt7b.h>
#include <Fonts/FreeMonoBold18pt7b.h>
#include <GxEPD2_BW.h>
#include <SPI.h>
#include <math.h>
#include <stdio.h>
#include <qrcode.h>

#include "app_config.h"
#include "board_pins.h"
#include "node_client.h"
#include "project_info.h"
#include "settings.h"

namespace {

using Panel = GxEPD2_579_GDEY0579T93;
GxEPD2_BW<Panel, Panel::HEIGHT> display(
    Panel(BoardPins::kEpdCs, BoardPins::kEpdDc, BoardPins::kEpdReset,
          BoardPins::kEpdBusy));

constexpr int16_t kScreenWidth = 792;
constexpr int16_t kTableLeft = 492;
constexpr int16_t kSeparatorY = 190;
bool firstDisplayRefresh = true;

void setFont(const GFXfont* font) {
  display.setFont(font);
  display.setTextColor(GxEPD_BLACK);
  display.setTextWrap(false);
}

void printText(const int16_t x, const int16_t baseline, const char* text) {
  display.setCursor(x, baseline);
  display.print(text);
}

int16_t textRight(const int16_t x, const int16_t baseline, const char* text) {
  int16_t x1 = 0;
  int16_t y1 = 0;
  uint16_t w = 0;
  uint16_t h = 0;
  display.getTextBounds(text, x, baseline, &x1, &y1, &w, &h);
  return static_cast<int16_t>(x1 + w);
}

void printCentered(const int16_t left, const int16_t right,
                   const int16_t baseline, const char* text) {
  int16_t x1 = 0;
  int16_t y1 = 0;
  uint16_t w = 0;
  uint16_t h = 0;
  display.getTextBounds(text, 0, baseline, &x1, &y1, &w, &h);
  const int16_t x = left + ((right - left) - static_cast<int16_t>(w)) / 2 - x1;
  printText(x, baseline, text);
}

bool drawQr(const char* content, const int16_t left, const int16_t top,
            const int16_t maxPixels) {
  if (content == nullptr || *content == '\0') return false;
  constexpr uint8_t version = 4;
  const uint16_t bufferSize = qrcode_getBufferSize(version);
  uint8_t* modules = static_cast<uint8_t*>(malloc(bufferSize));
  if (modules == nullptr) return false;

  QRCode code;
  const int8_t result =
      qrcode_initText(&code, modules, version, ECC_LOW, content);
  if (result < 0) {
    free(modules);
    return false;
  }

  constexpr int16_t quiet = 2;
  const int16_t moduleCount = code.size + quiet * 2;
  const int16_t scale = maxPixels / moduleCount;
  if (scale < 1) {
    free(modules);
    return false;
  }

  const int16_t actual = moduleCount * scale;
  display.fillRect(left, top, actual, actual, GxEPD_WHITE);
  display.drawRect(left, top, actual, actual, GxEPD_BLACK);
  for (uint8_t y = 0; y < code.size; ++y) {
    for (uint8_t x = 0; x < code.size; ++x) {
      if (!qrcode_getModule(&code, x, y)) continue;
      display.fillRect(left + (x + quiet) * scale,
                       top + (y + quiet) * scale, scale, scale,
                       GxEPD_BLACK);
    }
  }
  free(modules);
  return true;
}

// Adafruit GFX FreeMono fonts used by this project are ASCII-only. Draw the
// degree glyph as geometry so temperatures display as 21.5°C without relying
// on an unsupported Unicode character.
int16_t printTemperature(const int16_t x, const int16_t baseline,
                         const float temperatureC, const uint8_t decimals,
                         const bool small = false) {
  char number[16] = {};
  snprintf(number, sizeof(number), decimals == 0 ? "%.0f" : "%.1f",
           temperatureC);
  printText(x, baseline, number);

  const int16_t numberRight = textRight(x, baseline, number);
  const int16_t degreeX = numberRight + (small ? 4 : 5);
  const int16_t degreeY = baseline - (small ? 9 : 13);
  const int16_t degreeRadius = small ? 2 : 3;
  display.drawCircle(degreeX, degreeY, degreeRadius, GxEPD_BLACK);

  const int16_t cX = degreeX + (small ? 6 : 8);
  printText(cX, baseline, "C");
  return textRight(cX, baseline, "C");
}

void strokeLine(const int16_t x0, const int16_t y0, const int16_t x1,
                const int16_t y1, const uint8_t thickness) {
  const int8_t radius = static_cast<int8_t>(thickness / 2);
  for (int8_t dx = -radius; dx <= radius; ++dx) {
    for (int8_t dy = -radius; dy <= radius; ++dy) {
      if (dx * dx + dy * dy <= radius * radius) {
        display.drawLine(x0 + dx, y0 + dy, x1 + dx, y1 + dy, GxEPD_BLACK);
      }
    }
  }
}

void drawSolidCloud(const int16_t centerX, const int16_t baselineY,
                    const int16_t scalePercent, const uint16_t color) {
  const int16_t rSmall = 25 * scalePercent / 100;
  const int16_t rLarge = 38 * scalePercent / 100;
  const int16_t bodyHalf = 70 * scalePercent / 100;
  const int16_t bodyHeight = 40 * scalePercent / 100;

  display.fillCircle(centerX - 43 * scalePercent / 100,
                     baselineY - 25 * scalePercent / 100, rSmall, color);
  display.fillCircle(centerX, baselineY - 42 * scalePercent / 100, rLarge,
                     color);
  display.fillCircle(centerX + 45 * scalePercent / 100,
                     baselineY - 24 * scalePercent / 100, rSmall, color);
  display.fillRoundRect(centerX - bodyHalf, baselineY - bodyHeight,
                        bodyHalf * 2, bodyHeight, bodyHeight / 2, color);
}

void drawMist() {
  display.fillRoundRect(63, 72, 43, 6, 3, GxEPD_BLACK);
  display.fillRoundRect(34, 89, 79, 6, 3, GxEPD_BLACK);
  display.fillRoundRect(35, 106, 131, 6, 3, GxEPD_BLACK);
  display.fillRoundRect(61, 123, 96, 6, 3, GxEPD_BLACK);
  display.fillRoundRect(64, 140, 59, 6, 3, GxEPD_BLACK);
}

void drawBrokenClouds() {
  drawSolidCloud(137, 128, 70, GxEPD_BLACK);
  drawSolidCloud(96, 165, 102, GxEPD_WHITE);
  drawSolidCloud(96, 165, 96, GxEPD_BLACK);
}

void drawThunderstorm() {
  drawSolidCloud(96, 145, 98, GxEPD_BLACK);
  display.fillTriangle(67, 113, 95, 113, 76, 145, GxEPD_WHITE);
  display.fillTriangle(74, 135, 101, 135, 58, 179, GxEPD_WHITE);
  display.fillTriangle(76, 119, 88, 119, 71, 140, GxEPD_BLACK);
  display.fillTriangle(76, 139, 88, 139, 63, 170, GxEPD_BLACK);
}

void drawClearSky() {
  display.fillCircle(85, 121, 55, GxEPD_BLACK);
}

void drawSnowflake() {
  constexpr int16_t cx = 84;
  constexpr int16_t cy = 120;
  constexpr int16_t radius = 58;

  strokeLine(cx, cy - radius, cx, cy + radius, 7);
  strokeLine(cx - radius, cy, cx + radius, cy, 7);
  strokeLine(cx - 41, cy - 41, cx + 41, cy + 41, 7);
  strokeLine(cx + 41, cy - 41, cx - 41, cy + 41, 7);

  constexpr int16_t branch = 13;
  constexpr int16_t arm = 39;
  strokeLine(cx, cy - arm, cx - branch, cy - arm + branch, 4);
  strokeLine(cx, cy - arm, cx + branch, cy - arm + branch, 4);
  strokeLine(cx, cy + arm, cx - branch, cy + arm - branch, 4);
  strokeLine(cx, cy + arm, cx + branch, cy + arm - branch, 4);
  strokeLine(cx - arm, cy, cx - arm + branch, cy - branch, 4);
  strokeLine(cx - arm, cy, cx - arm + branch, cy + branch, 4);
  strokeLine(cx + arm, cy, cx + arm - branch, cy - branch, 4);
  strokeLine(cx + arm, cy, cx + arm - branch, cy + branch, 4);
  display.fillCircle(cx, cy, 8, GxEPD_WHITE);
}

void drawRain() {
  display.fillCircle(125, 89, 31, GxEPD_BLACK);
  drawSolidCloud(92, 144, 86, GxEPD_WHITE);
  drawSolidCloud(92, 144, 80, GxEPD_BLACK);
  strokeLine(70, 153, 64, 170, 5);
  strokeLine(98, 153, 92, 174, 5);
  strokeLine(126, 153, 120, 170, 5);
}

void drawUnknown() {
  display.drawCircle(85, 121, 54, GxEPD_BLACK);
  strokeLine(47, 159, 123, 83, 5);
}

const char* weatherLabel(const WeatherKind kind) {
  switch (kind) {
    case WeatherKind::kMist: return "Mist";
    case WeatherKind::kClouds: return "Broken Clouds";
    case WeatherKind::kThunderstorm: return "Thunderstorm";
    case WeatherKind::kClear: return "Clear Sky";
    case WeatherKind::kSnow: return "Snow";
    case WeatherKind::kRain: return "Rain";
    case WeatherKind::kUnknown:
    default: return "No data";
  }
}

void drawWeatherPanel(const WeatherSnapshot& weather) {
  const WeatherKind kind = weather.currentValid ? weather.kind : WeatherKind::kUnknown;
  switch (kind) {
    case WeatherKind::kMist: drawMist(); break;
    case WeatherKind::kClouds: drawBrokenClouds(); break;
    case WeatherKind::kThunderstorm: drawThunderstorm(); break;
    case WeatherKind::kClear: drawClearSky(); break;
    case WeatherKind::kSnow: drawSnowflake(); break;
    case WeatherKind::kRain: drawRain(); break;
    default: drawUnknown(); break;
  }
  // Put current weather temperature and city into the prominent center area.
  setFont(&FreeMonoBold9pt7b);
  printCentered(170, 489, 22, weather.city);
  if (weather.currentValid && isfinite(weather.temperatureC)) {
    setFont(&FreeMonoBold18pt7b);
    printTemperature(260, 72, weather.temperatureC, 1);
  }
  setFont(&FreeMonoBold12pt7b);
  printCentered(170, 489, 105, weatherLabel(kind));
  char text[50];
  setFont(&FreeMono9pt7b);
  if (weather.pressureHpa > 0) {
    snprintf(text, sizeof(text), "Pressure %u hPa", weather.pressureHpa);
    printCentered(175, 490, 137, text);
  }
  if (weather.airQualityValid) {
    snprintf(text, sizeof(text), "EU AQI %u   PM2.5 %.0f", weather.airQualityIndex, weather.pm25);
    printCentered(175, 490, 158, text);
  }
  if (weather.updatedAtEpoch > 1000000000) {
    struct tm local {};
    localtime_r(&weather.updatedAtEpoch, &local);
    char timeBuf[25] = {};
    strftime(timeBuf, sizeof(timeBuf), "Updated %d.%m %H:%M", &local);
    setFont(&FreeMono9pt7b);
    printCentered(175, 490, 180, timeBuf);
  }
}

void formatLastUpdate(const time_t updatedAt, char* output,
                      const size_t outputSize) {
  if (updatedAt < 1000000000) {
    snprintf(output, outputSize, "--");
    return;
  }

  struct tm localTime {};
  localtime_r(&updatedAt, &localTime);
  strftime(output, outputSize, "%d.%m %H:%M", &localTime);
}

void printMissingReading(const int16_t x, const int16_t baseline) {
  // Crossed-out tiny sensor icon: configured, but all read attempts failed.
  const int16_t left = x + 4;
  const int16_t top = baseline - 20;
  display.drawRoundRect(left, top, 16, 19, 4, GxEPD_BLACK);
  display.drawCircle(left + 8, top + 8, 3, GxEPD_BLACK);
  display.drawLine(left - 2, top + 20, left + 19, top - 3, GxEPD_BLACK);
  setFont(&FreeMonoBold9pt7b);
  printText(left + 25, baseline - 2, "--");
}

void printSensorValue(const int16_t x, const int16_t baseline,
                      const SensorReading& reading) {
  if (!reading.valid || !reading.fresh || !isfinite(reading.temperatureC) ||
      !isfinite(reading.humidityPercent)) {
    printMissingReading(x, baseline);
    return;
  }
  setFont(&FreeMonoBold9pt7b);
  int16_t right = printTemperature(x, baseline, reading.temperatureC, 1, true);
  char humidity[16] = {};
  snprintf(humidity, sizeof(humidity), " %.0f%%", reading.humidityPercent);
  setFont(&FreeMono9pt7b);
  printText(right + 1, baseline, humidity);
}

void printTrimmedLabel(int16_t x, int16_t baseline, const String& name) {
  String cut = name;
  if (cut.length() > 10) cut = cut.substring(0, 9) + ".";
  setFont(&FreeMonoBold9pt7b);
  printText(x, baseline, cut.c_str());
}

void drawDetails(const WeatherSnapshot& weather, const SensorReading& localSensor,
                 const uint8_t sensorPage) {
  (void)weather;
  const int16_t lx = 502;
  display.drawLine(kTableLeft, 7, kTableLeft, 185, GxEPD_BLACK);
  setFont(&FreeMonoBold9pt7b);
  printText(lx, 19, "SENSORS");
  // Four remote rows fit next to the weather panel, so the common setup
  // with two dual-sensor nodes is visible on one screen. Larger installations
  // can still be paged with the rotary control.
  const uint8_t pages = (NodeClient::readingCount + 3) / 4;
  if (pages > 1) {
    char hint[15];
    snprintf(hint, sizeof(hint), "%u/%u", (sensorPage % pages) + 1, pages);
    setFont(&FreeMono9pt7b);
    printText(743, 20, hint);
  }
  display.drawLine(lx, 25, 788, 25, GxEPD_BLACK);
  // The physically connected station sensor always gets its own strong border.
  display.drawRoundRect(500, 29, 289, 30, 5, GxEPD_BLACK);
  display.drawRoundRect(501, 30, 287, 28, 4, GxEPD_BLACK);
  printTrimmedLabel(lx + 7, 49, "LOCAL");
  printSensorValue(643, 52, localSensor);

  const uint8_t start = pages > 0 ? (sensorPage % pages) * 4 : 0;
  for (uint8_t shown = 0; shown < 4; ++shown) {
    const uint8_t entryIndex = start + shown;
    if (entryIndex >= NodeClient::readingCount) break;
    const auto& entry = NodeClient::readings[entryIndex];
    const int16_t y = 62 + shown * 29;
    display.drawRoundRect(502, y, 285, 26, 4, GxEPD_BLACK);
    printTrimmedLabel(lx + 6, y + 18, entry.name);
    printSensorValue(643, y + 21, entry.reading);
  }
}

void drawForecast(const WeatherSnapshot& weather) {
  constexpr int16_t firstX = 18;
  constexpr int16_t step = 96;
  constexpr int16_t temperatureBaseline = 216;
  constexpr int16_t precipitationBaseline = 241;
  constexpr int16_t hourBaseline = 265;
  char text[16] = {};

  display.drawLine(0, kSeparatorY, kScreenWidth - 1, kSeparatorY, GxEPD_BLACK);

  for (uint8_t i = 0; i < AppConfig::kForecastPoints; ++i) {
    const int16_t x = firstX + i * step;

    setFont(&FreeMonoBold12pt7b);
    if (weather.forecast[i].valid && !isnan(weather.forecast[i].temperatureC)) {
      printTemperature(x, temperatureBaseline, weather.forecast[i].temperatureC,
                       0);
    } else {
      printText(x, temperatureBaseline, "--");
    }

    setFont(&FreeMono9pt7b);
    if (weather.forecast[i].valid && weather.forecast[i].precipitationValid) {
      snprintf(text, sizeof(text), "P%u%%",
               weather.forecast[i].precipitationProbabilityPercent);
    } else {
      snprintf(text, sizeof(text), "P--");
    }
    printText(x, precipitationBaseline, text);

    if (weather.forecast[i].valid && weather.forecast[i].hour >= 0) {
      snprintf(text, sizeof(text), "%02d:00", weather.forecast[i].hour);
    } else {
      snprintf(text, sizeof(text), "--:--");
    }
    printText(x, hourBaseline, text);
  }
}

void drawScreen(const WeatherSnapshot& weather,
                const SensorReading& localSensor, uint8_t sensorPage) {
  display.fillScreen(GxEPD_WHITE);
  drawWeatherPanel(weather);
  drawDetails(weather, localSensor, sensorPage);
  drawForecast(weather);
}

}  // namespace

namespace DisplayUi {

void begin() {
  pinMode(BoardPins::kEpdPower, OUTPUT);
  digitalWrite(BoardPins::kEpdPower, HIGH);
  delay(100);

  SPI.begin(BoardPins::kEpdSck, -1, BoardPins::kEpdMosi, BoardPins::kEpdCs);
  display.epd2.selectSPI(
      SPI, SPISettings(AppConfig::kEpdSpiFrequencyHz, MSBFIRST, SPI_MODE0));
  display.setRotation(AppConfig::kDisplayRotation);
  display.setTextWrap(false);
}

void render(const WeatherSnapshot& weather, const SensorReading& localSensor,
            uint8_t sensorPage) {
  display.init(0, firstDisplayRefresh, 10, false);
  firstDisplayRefresh = false;
  display.setRotation(AppConfig::kDisplayRotation);
  display.setFullWindow();
  display.firstPage();
  do { drawScreen(weather, localSensor, sensorPage); } while (display.nextPage());
  display.hibernate();
}

void renderGallery(const uint8_t* bitmap) {
  if (bitmap == nullptr) return;
  display.init(0, firstDisplayRefresh, 10, false);
  firstDisplayRefresh = false;
  display.setRotation(AppConfig::kDisplayRotation);
  display.setFullWindow();
  display.firstPage();
  do {
    display.fillScreen(GxEPD_WHITE);
    display.drawBitmap(0, 0, bitmap, 792, 272, GxEPD_BLACK);
  } while (display.nextPage());
  display.hibernate();
}

void renderInfo(const String& lastIp, const uint32_t uptimeMinutes,
                const bool portalActive) {
  display.init(0, firstDisplayRefresh, 10, false);
  firstDisplayRefresh = false;
  display.setRotation(AppConfig::kDisplayRotation);
  display.setFullWindow();
  display.firstPage();
  do {
    display.fillScreen(GxEPD_WHITE);
    const StationSettings& cfg = SettingsStore::settings;

    setFont(&FreeMonoBold18pt7b);
    printText(20, 38, "STATION INFORMATION");
    display.drawLine(20, 49, 775, 49, GxEPD_BLACK);

    setFont(&FreeMonoBold9pt7b);
    printText(22, 76, "VERSION");
    printText(22, 103, "HOME IP");
    printText(22, 130, "LOCATION");
    printText(22, 157, "REFRESH");
    printText(22, 184, "NODES");
    printText(22, 211, "PANEL");

    char line[110] = {};
    setFont(&FreeMono9pt7b);
    snprintf(line, sizeof(line), "%s | uptime %lum", ProjectInfo::kVersion,
             static_cast<unsigned long>(uptimeMinutes));
    printText(148, 76, line);
    printText(148, 103,
              lastIp.isEmpty() ? "not connected" : lastIp.c_str());
    snprintf(line, sizeof(line), "%s | %.4f,%.4f", cfg.city.c_str(),
             cfg.latitude, cfg.longitude);
    printText(148, 130, line);
    snprintf(line, sizeof(line), "weather %um | sensors %um | pictures %um",
             cfg.weatherMinutes, cfg.sensorMinutes, cfg.galleryMinutes);
    printText(148, 157, line);
    snprintf(line, sizeof(line), "%u remote nodes | local DHT11",
             cfg.nodeCount);
    printText(148, 184, line);
    printText(148, 211,
              portalActive ? "OPEN at 192.168.4.1"
                           : "hold knob 2.5s to open AP");

    display.drawLine(20, 224, 525, 224, GxEPD_BLACK);
    setFont(&FreeMono9pt7b);
    printText(22, 249, "Click back | MENU weather | EXIT gallery");

    drawQr(ProjectInfo::kPortalUrl, 542, 55, 112);
    drawQr(ProjectInfo::kProjectUrl, 670, 55, 112);
    setFont(&FreeMono9pt7b);
    printCentered(540, 662, 186, "PANEL");
    printCentered(666, 788, 186, "PROJECT");
    printCentered(535, 788, 217, "Scan after opening the setup AP");
    printCentered(535, 788, 241, "PROJECT WEBSITE");
  } while (display.nextPage());
  display.hibernate();
}

void renderSetup(const String& ssid, const String& apPassword,
                 const String& adminUser, const String& adminPassword,
                 const String& portalUrl, const String& projectUrl) {
  display.init(0, firstDisplayRefresh, 10, false);
  firstDisplayRefresh = false;
  display.setRotation(AppConfig::kDisplayRotation);
  display.setFullWindow();
  display.firstPage();
  do {
    display.fillScreen(GxEPD_WHITE);
    setFont(&FreeMonoBold18pt7b);
    printText(18, 37, "DEVICE SETUP");
    display.drawLine(18, 48, 775, 48, GxEPD_BLACK);

    setFont(&FreeMonoBold9pt7b);
    printText(20, 77, "SETUP WI-FI");
    printText(20, 109, "WI-FI PASS");
    printText(20, 141, "WEB USER");
    printText(20, 173, "WEB PASS");
    printText(20, 205, "OPEN");

    setFont(&FreeMono9pt7b);
    printText(160, 77, ssid.c_str());
    printText(160, 109, apPassword.c_str());
    printText(160, 141, adminUser.c_str());
    printText(160, 173, adminPassword.c_str());
    printText(160, 205, portalUrl.c_str());

    display.drawLine(18, 220, 520, 220, GxEPD_BLACK);
    setFont(&FreeMono9pt7b);
    printText(20, 245, "AP PASS and WEB PASS are different");
    printText(20, 266, "EXIT gallery | MENU weather | hold knob setup");

    drawQr(portalUrl.c_str(), 542, 54, 112);
    drawQr(projectUrl.c_str(), 670, 54, 112);
    setFont(&FreeMono9pt7b);
    printCentered(540, 662, 185, "PANEL");
    printCentered(666, 788, 185, "PROJECT");
    printCentered(535, 788, 215, "Management and project QR codes");
    printCentered(535, 788, 240, "Hold rotary to show this page again");
  } while (display.nextPage());
  display.hibernate();
}
} // namespace DisplayUi
