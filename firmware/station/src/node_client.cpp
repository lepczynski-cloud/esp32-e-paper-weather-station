// SPDX-License-Identifier: GPL-3.0-only
#include "node_client.h"

#include <ArduinoJson.h>
#include <ESPmDNS.h>
#include <HTTPClient.h>
#include <WiFi.h>
#include <WiFiClient.h>
#include <mbedtls/md.h>
#include <math.h>
#include <time.h>

#include "app_config.h"

namespace NodeClient {
Entry readings[kMaxReadings];
uint8_t readingCount = 0;

namespace {
constexpr char kReadingsPath[] = "/api/v1/readings";
ServiceCallback serviceCallback = nullptr;
IPAddress lastKnownAddresses[AppConfig::kMaxNodes];
String lastKnownAddressKeys[AppConfig::kMaxNodes];
bool lastKnownAddressValid[AppConfig::kMaxNodes] = {};

void serviceUi() {
  if (serviceCallback != nullptr) serviceCallback();
}

void cooperativeDelay(const uint32_t durationMs) {
  const uint32_t startedAt = millis();
  while (millis() - startedAt < durationMs) {
    serviceUi();
    delay(20);
  }
}

String shortName(const String& node, const String& label) {
  const String prefix = node.substring(0, 7);
  const size_t remaining =
      15 > prefix.length() + 1 ? 15 - prefix.length() - 1 : 1;
  return prefix + " " + label.substring(0, remaining);
}

void appendSensor(const String& nodeName, const String& label,
                  const String& state) {
  if (readingCount >= kMaxReadings) return;
  Entry& slot = readings[readingCount++];
  slot.name = shortName(nodeName, label);
  slot.nodeName = nodeName;
  slot.state = state;
  slot.reading = SensorData::invalidReading();
  slot.rssiDbm = 0;
  slot.ageSeconds = 0;
}

bool hexNibble(const char c, uint8_t& value) {
  if (c >= '0' && c <= '9') value = static_cast<uint8_t>(c - '0');
  else if (c >= 'a' && c <= 'f') value = static_cast<uint8_t>(c - 'a' + 10);
  else if (c >= 'A' && c <= 'F') value = static_cast<uint8_t>(c - 'A' + 10);
  else return false;
  return true;
}

bool decodeSecret(const String& text, uint8_t key[32]) {
  if (text.length() != 64) return false;
  for (size_t i = 0; i < 32; ++i) {
    uint8_t high = 0;
    uint8_t low = 0;
    if (!hexNibble(text[i * 2], high) || !hexNibble(text[i * 2 + 1], low)) {
      return false;
    }
    key[i] = static_cast<uint8_t>((high << 4) | low);
  }
  return true;
}

String toHex(const uint8_t* data, const size_t length) {
  static const char digits[] = "0123456789abcdef";
  String result;
  result.reserve(length * 2);
  for (size_t i = 0; i < length; ++i) {
    result += digits[(data[i] >> 4) & 0x0F];
    result += digits[data[i] & 0x0F];
  }
  return result;
}

String randomNonce() {
  uint8_t bytes[16] = {};
  for (size_t i = 0; i < sizeof(bytes); i += 4) {
    const uint32_t value = esp_random();
    memcpy(bytes + i, &value, sizeof(value));
  }
  return toHex(bytes, sizeof(bytes));
}

bool signRequest(const String& secret, const String& nodeId,
                 const String& nonce, String& signature) {
  uint8_t key[32] = {};
  if (!decodeSecret(secret, key)) return false;
  const String message = String("GET\n") + kReadingsPath + "\n" + nodeId +
                         "\n" + nonce;
  const mbedtls_md_info_t* info =
      mbedtls_md_info_from_type(MBEDTLS_MD_SHA256);
  if (info == nullptr) return false;
  uint8_t digest[32] = {};
  if (mbedtls_md_hmac(info, key, sizeof(key),
                      reinterpret_cast<const unsigned char*>(message.c_str()),
                      message.length(), digest) != 0) {
    return false;
  }
  signature = toHex(digest, sizeof(digest));
  return true;
}

String addressCacheKey(const NodeConfig& node) {
  return node.id + "@" + node.host;
}

void rememberAddress(const NodeConfig& node, const uint8_t nodeIndex,
                     const IPAddress& address) {
  if (nodeIndex >= AppConfig::kMaxNodes) return;
  lastKnownAddressKeys[nodeIndex] = addressCacheKey(node);
  lastKnownAddresses[nodeIndex] = address;
  lastKnownAddressValid[nodeIndex] = true;
}

bool resolveHost(const NodeConfig& node, const uint8_t nodeIndex,
                 IPAddress& address, const bool allowCachedAddress) {
  const IPAddress zero(0, 0, 0, 0);
  if (address.fromString(node.host)) {
    rememberAddress(node, nodeIndex, address);
    return true;
  }

  // Once a node has answered successfully, use its last known IP first. This
  // avoids making every periodic reading depend on multicast DNS. If the DHCP
  // lease changes and the HTTP request fails, the retry path performs a fresh
  // mDNS/DNS lookup and updates this cache.
  if (allowCachedAddress && nodeIndex < AppConfig::kMaxNodes &&
      lastKnownAddressValid[nodeIndex] &&
      lastKnownAddressKeys[nodeIndex] == addressCacheKey(node)) {
    address = lastKnownAddresses[nodeIndex];
    return true;
  }

  String lookup = node.host;
  if (lookup.endsWith(".local")) {
    lookup.remove(lookup.length() - 6);
    address = MDNS.queryHost(lookup.c_str(), 2500);
    if (address != zero) {
      rememberAddress(node, nodeIndex, address);
      return true;
    }
  }

  if (WiFi.hostByName(node.host.c_str(), address) == 1 && address != zero) {
    rememberAddress(node, nodeIndex, address);
    return true;
  }

  return false;
}

SensorReading parseReading(JsonVariantConst entry, uint32_t& ageSeconds) {
  SensorReading result = SensorData::invalidReading();
  ageSeconds = entry["age_s"] | 0U;
  if (!(entry["valid"] | false)) return result;
  const float temperature = entry["temperature_c"] | NAN;
  const float humidity = entry["humidity_percent"] | NAN;
  if (!isfinite(temperature) || !isfinite(humidity) || humidity < 0 ||
      humidity > 100 || temperature < -40 || temperature > 80 ||
      ageSeconds > AppConfig::kNodeFreshMaxAgeSeconds) {
    return result;
  }
  result.temperatureC = temperature;
  result.humidityPercent = humidity;
  const time_t now = time(nullptr);
  result.updatedAtEpoch = now > 1000000000 ? now - ageSeconds : 0;
  result.valid = true;
  // A node may preserve the last valid DHT11 sample when a later sampling
  // cycle fails. Keep showing that bounded, timestamped value instead of
  // turning the sensor blank after one transient DHT error.
  result.fresh = entry["fresh"].isNull() ? true : entry["fresh"].as<bool>();
  return result;
}

struct FetchResult {
  String state = "network-unreachable";
  SensorReading inside = SensorData::invalidReading();
  SensorReading outside = SensorData::invalidReading();
  uint32_t insideAge = 0;
  uint32_t outsideAge = 0;
  uint32_t sampleDurationMs = 0;
  bool sampleCached = false;
  int rssi = 0;
};

FetchResult fetch(const NodeConfig& node, const uint8_t nodeIndex) {
  FetchResult result;
  if (node.id.isEmpty() || node.host.isEmpty() || node.secret.length() != 64) {
    result.state = "pairing-required";
    return result;
  }

  IPAddress address;
  bool haveAddress = resolveHost(node, nodeIndex, address, true);
  uint8_t networkFailures = 0;
  uint8_t noDataRetries = 0;
  const uint8_t maxRequests =
      AppConfig::kNodeHttpAttempts + AppConfig::kNodeNoDataRetries;

  for (uint8_t request = 1;
       request <= maxRequests && networkFailures < AppConfig::kNodeHttpAttempts;
       ++request) {
    serviceUi();

    if (!haveAddress) {
      result.state = "name-not-resolved";
      ++networkFailures;
    } else {
      const String nonce = randomNonce();
      String signature;
      if (!signRequest(node.secret, node.id, nonce, signature)) {
        result.state = "invalid-secret";
        return result;
      }

      WiFiClient client;
      HTTPClient http;
      const String url = String("http://") + address.toString() + kReadingsPath;
      if (!http.begin(client, url)) {
        result.state = "http-init-failed";
        ++networkFailures;
      } else {
        http.setConnectTimeout(AppConfig::kNodeConnectTimeoutMs);
        http.setTimeout(AppConfig::kNodeHttpTimeoutMs);
        http.useHTTP10(true);
        http.addHeader("X-Node-Id", node.id);
        http.addHeader("X-Nonce", nonce);
        http.addHeader("X-Signature", signature);

        const int status = http.GET();
        serviceUi();
        if (status == HTTP_CODE_OK) {
          JsonDocument json;
          const DeserializationError parsed =
              deserializeJson(json, http.getStream());
          http.end();

          if (parsed || (json["schema"] | 0) != 2 ||
              String(json["node_id"] | "") != node.id) {
            result.state = "invalid-response";
            ++networkFailures;
          } else {
            result.inside = parseReading(json["inside"], result.insideAge);
            result.outside = parseReading(json["outside"], result.outsideAge);
            result.rssi = json["rssi_dbm"] | 0;
            result.sampleDurationMs = json["sample_duration_ms"] | 0U;
            result.sampleCached = json["sample_cached"] | false;

            if (result.inside.valid && result.outside.valid) {
              result.state = result.inside.fresh && result.outside.fresh
                                 ? "ok"
                                 : "last-good";
            } else if (result.inside.valid || result.outside.valid) {
              result.state = "partial";
            } else {
              result.state = "sensors-unavailable";
            }

            rememberAddress(node, nodeIndex, address);
            if (!result.inside.valid && !result.outside.valid &&
                noDataRetries < AppConfig::kNodeNoDataRetries) {
              ++noDataRetries;
              Serial.printf(
                  "Sensor node %s returned no DHT data; waiting %ums before "
                  "one additional on-demand sample request\n",
                  node.name.c_str(), AppConfig::kNodeNoDataRetryDelayMs);
              cooperativeDelay(AppConfig::kNodeNoDataRetryDelayMs);
              continue;
            }

            Serial.printf(
                "Sensor node %s replied: sample=%lums cached=%s state=%s "
                "request=%u/%u\n",
                node.name.c_str(),
                static_cast<unsigned long>(result.sampleDurationMs),
                result.sampleCached ? "yes" : "no", result.state.c_str(),
                request, maxRequests);
            return result;
          }
        } else {
          if (status == HTTP_CODE_UNAUTHORIZED ||
              status == HTTP_CODE_FORBIDDEN) {
            result.state = "authentication-failed";
            http.end();

            // A stale cached IP can point to another device after a DHCP
            // change. Retry authentication only if a fresh lookup gives a
            // different address; never loop on a genuine secret mismatch.
            IPAddress refreshed;
            if (request < maxRequests &&
                resolveHost(node, nodeIndex, refreshed, false) &&
                refreshed != address) {
              address = refreshed;
              haveAddress = true;
              cooperativeDelay(150);
              continue;
            }
            return result;
          }

          result.state = status <= 0 ? "network-unreachable"
                                     : String("http-") + status;
          const bool transient =
              status <= 0 || status == 408 || status == 429 || status >= 500;
          http.end();
          if (!transient) return result;
          ++networkFailures;
        }
      }
    }

    Serial.printf(
        "Sensor node %s (%s): request %u/%u failed (%s), network failure "
        "%u/%u\n",
        node.name.c_str(), node.host.c_str(), request, maxRequests,
        result.state.c_str(), networkFailures, AppConfig::kNodeHttpAttempts);

    if (request < maxRequests &&
        networkFailures < AppConfig::kNodeHttpAttempts) {
      IPAddress refreshed;
      haveAddress = resolveHost(node, nodeIndex, refreshed, false);
      if (haveAddress) address = refreshed;
      cooperativeDelay(AppConfig::kNodeRetryDelayMs);
    }
  }

  return result;
}
}  // namespace

void setServiceCallback(const ServiceCallback callback) {
  serviceCallback = callback;
}

void refreshOffline() {
  readingCount = 0;
  const StationSettings& config = SettingsStore::settings;
  for (uint8_t i = 0; i < config.nodeCount; ++i) {
    const NodeConfig& node = config.nodes[i];
    if (!node.enabled || readingCount + 2 > kMaxReadings) continue;
    appendSensor(node.name, node.insideLabel, "station-offline");
    appendSensor(node.name, node.outsideLabel, "station-offline");
  }
}

void refresh() {
  readingCount = 0;
  const StationSettings& config = SettingsStore::settings;
  for (uint8_t i = 0; i < config.nodeCount; ++i) {
    const NodeConfig& node = config.nodes[i];
    if (!node.enabled || readingCount + 2 > kMaxReadings) continue;
    const uint8_t start = readingCount;
    appendSensor(node.name, node.insideLabel, "waiting");
    appendSensor(node.name, node.outsideLabel, "waiting");

    serviceUi();
    const FetchResult fetched = fetch(node, i);
    serviceUi();
    for (uint8_t offset = 0; offset < 2; ++offset) {
      readings[start + offset].rssiDbm = fetched.rssi;
    }
    readings[start].reading = fetched.inside;
    readings[start].ageSeconds = fetched.insideAge;
    readings[start].state = fetched.inside.valid
                                ? (fetched.inside.fresh ? "ok" : "last-good")
                                : fetched.state;
    readings[start + 1].reading = fetched.outside;
    readings[start + 1].ageSeconds = fetched.outsideAge;
    readings[start + 1].state =
        fetched.outside.valid
            ? (fetched.outside.fresh ? "ok" : "last-good")
            : fetched.state;
  }
}
}  // namespace NodeClient
