// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <stdint.h>

namespace AppConfig {
constexpr uint8_t kForecastPoints = 8;
constexpr uint8_t kDisplayRotation = 0;
constexpr uint32_t kEpdSpiFrequencyHz = 4000000;
constexpr uint8_t kDhtReadAttempts = 4;
constexpr uint16_t kDhtRetryDelayMs = 2200;
constexpr uint16_t kDhtStartupDelayMs = 2500;
constexpr uint32_t kWifiConnectTimeoutMs = 30000;
constexpr uint32_t kWifiRetryIntervalMs = 30000;
constexpr uint32_t kTimeSyncTimeoutMs = 8000;
constexpr uint16_t kHttpTimeoutMs = 12000;
constexpr uint8_t kHttpAttempts = 2;
constexpr uint16_t kNodeConnectTimeoutMs = 4000;
// An on-demand DHT11 cycle can include four attempts separated by 2.2 s.
// Keep the HTTP response timeout safely above that worst-case sensor time.
constexpr uint16_t kNodeHttpTimeoutMs = 18000;
constexpr uint8_t kNodeHttpAttempts = 3;
constexpr uint16_t kNodeRetryDelayMs = 1000;
constexpr uint8_t kNodeNoDataRetries = 1;
constexpr uint16_t kNodeNoDataRetryDelayMs = 3000;
constexpr uint32_t kNodeFreshMaxAgeSeconds = 2UL * 60UL * 60UL;
constexpr uint32_t kConfigWindowMs = 10UL * 60UL * 1000UL;
constexpr uint8_t kMaxNodes = 8;
constexpr uint8_t kMaxGalleryImages = 30;
constexpr char kTimeZone[] = "CET-1CEST,M3.5.0,M10.5.0/3";
constexpr char kNtpServer1[] = "pool.ntp.org";
constexpr char kNtpServer2[] = "time.nist.gov";
}  // namespace AppConfig
