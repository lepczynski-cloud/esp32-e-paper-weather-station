// SPDX-License-Identifier: MIT
// Independent ESP32-C3 dual-DHT11 node. USB-only provisioning, DHCP by
// default, optional static IPv4, mDNS discovery and HMAC-authenticated
// read-only HTTP endpoints. The node never creates a configuration AP.
#include <Arduino.h>
#include <ArduinoJson.h>
#include <DHT.h>
#include <ESPmDNS.h>
#include <Preferences.h>
#include <WebServer.h>
#include <WiFi.h>
#include <esp_system.h>
#include <mbedtls/md.h>
#include <math.h>

namespace {
constexpr char kFirmwareVersion[] = "4.10.0";
constexpr char kSerialProtocol[] = "epaper-weather-node-usb-v1";
constexpr int kInsidePin = 4;
constexpr int kOutsidePin = 5;
constexpr uint8_t kDhtAttempts = 4;
constexpr uint32_t kDhtRetryMs = 2200;
constexpr uint32_t kReconnectMs = 10000;
constexpr uint32_t kDhtStartupDelayMs = 2500;
constexpr uint32_t kSuccessfulSampleCacheMs = 30000;
constexpr uint32_t kFailedSampleCacheMs = 2500;
constexpr uint32_t kSerialReadyIntervalMs = 2000;
constexpr size_t kMaxCommandBytes = 2400;
constexpr uint8_t kRememberedNonces = 8;

struct Configuration {
  String ssid;
  String wifiPassword;
  String secret;
  String nodeName = "Greenhouse";
  String insideName = "Inside";
  String outsideName = "Outside";
  bool useStatic = false;
  IPAddress ip {192, 168, 100, 60};
  IPAddress gateway {192, 168, 100, 1};
  IPAddress subnet {255, 255, 255, 0};
  IPAddress dns {192, 168, 100, 1};
  bool configured = false;
} config;

struct Sample {
  float temperature = NAN;
  float humidity = NAN;
  uint32_t atMs = 0;
  bool valid = false;
  // Indicates whether the latest completed sampling cycle refreshed this
  // sensor. A failed cycle never discards the last plausible measurement.
  bool latestCycleOk = false;
  uint16_t consecutiveFailures = 0;
};

Sample inside;
Sample outside;
DHT dhtInside(kInsidePin, DHT11);
DHT dhtOutside(kOutsidePin, DHT11);
WebServer server(80);
bool serverStarted = false;
bool mdnsStarted = false;
bool wasConnected = false;
uint32_t lastWifiAttempt = 0;
uint32_t wifiDisconnectCount = 0;
uint32_t wifiReconnectCount = 0;
uint32_t sampleId = 0;
uint32_t lastSampleAttemptMs = 0;
uint32_t lastSampleDurationMs = 0;
uint32_t dhtReadyAt = 0;
bool haveCompletedSample = false;
bool lastResponseUsedCache = false;
uint32_t restartAt = 0;
uint32_t nextSerialReadyAt = 0;
String usbSerialBuffer;
String uartSerialBuffer;
String recentNonces[kRememberedNonces];
uint8_t nonceCursor = 0;

String toHex(const uint8_t* data, size_t length);
String secretFingerprint();
void ensureRecentSample();

String nodeId() {
  const uint64_t mac = ESP.getEfuseMac();
  char value[9] = {};
  snprintf(value, sizeof(value), "%06lX",
           static_cast<unsigned long>(mac & 0xFFFFFF));
  return String(value);
}

String hostname() {
  String value = String("weather-node-") + nodeId();
  value.toLowerCase();
  return value;
}

bool printable(const String& value, const size_t maxLength,
               const bool allowEmpty = false) {
  if (value.length() > maxLength || (!allowEmpty && value.isEmpty())) {
    return false;
  }
  for (size_t i = 0; i < value.length(); ++i) {
    const uint8_t character = static_cast<uint8_t>(value[i]);
    if (character < 32 || character == 127) return false;
  }
  return true;
}

bool validSecret(const String& value) {
  if (value.length() != 64) return false;
  for (size_t i = 0; i < value.length(); ++i) {
    const char c = value[i];
    if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') ||
          (c >= 'A' && c <= 'F'))) {
      return false;
    }
  }
  return true;
}

uint32_t addressNumber(const IPAddress& address) {
  return (uint32_t(address[0]) << 24) | (uint32_t(address[1]) << 16) |
         (uint32_t(address[2]) << 8) | address[3];
}

bool validStaticNetwork(const Configuration& value) {
  const uint32_t ip = addressNumber(value.ip);
  const uint32_t gateway = addressNumber(value.gateway);
  const uint32_t mask = addressNumber(value.subnet);
  const uint32_t inverse = ~mask;
  if (!mask || !inverse || (inverse & (inverse + 1)) != 0) return false;
  if ((ip & mask) != (gateway & mask)) return false;
  if ((ip & inverse) == 0 || (ip & inverse) == inverse) return false;
  if (value.ip == value.gateway || value.ip[0] >= 224 || value.ip[0] == 0) {
    return false;
  }
  const uint8_t first = value.ip[0];
  const uint8_t second = value.ip[1];
  return first == 10 || (first == 172 && second >= 16 && second <= 31) ||
         (first == 192 && second == 168);
}

bool validConfiguration(const Configuration& value) {
  return printable(value.ssid, 32) &&
         printable(value.wifiPassword, 63, true) &&
         printable(value.nodeName, 24) &&
         printable(value.insideName, 24) &&
         printable(value.outsideName, 24) && validSecret(value.secret) &&
         (!value.useStatic || validStaticNetwork(value));
}

void loadConfig() {
  Preferences nvs;
  if (!nvs.begin("node-settings", true)) return;
  const String text = nvs.getString("json", "");
  nvs.end();
  if (text.isEmpty()) return;

  JsonDocument json;
  if (deserializeJson(json, text)) return;
  config.ssid = String(json["ssid"] | "");
  config.wifiPassword = String(json["wifiPassword"] | "");
  config.nodeName = String(json["nodeName"] | "Greenhouse");
  config.insideName = String(json["insideName"] | "Inside");
  config.outsideName = String(json["outsideName"] | "Outside");
  config.secret = String(json["secret"] | "");
  config.useStatic = json["useStatic"] | false;
  IPAddress parsed;
  if (parsed.fromString(String(json["ip"] | ""))) config.ip = parsed;
  if (parsed.fromString(String(json["gateway"] | ""))) config.gateway = parsed;
  if (parsed.fromString(String(json["subnet"] | ""))) config.subnet = parsed;
  if (parsed.fromString(String(json["dns"] | ""))) config.dns = parsed;
  config.configured = validConfiguration(config);
}

bool persist(const Configuration& value) {
  JsonDocument json;
  json["schema"] = 2;
  json["ssid"] = value.ssid;
  json["wifiPassword"] = value.wifiPassword;
  json["nodeName"] = value.nodeName;
  json["insideName"] = value.insideName;
  json["outsideName"] = value.outsideName;
  json["secret"] = value.secret;
  json["useStatic"] = value.useStatic;
  json["ip"] = value.ip.toString();
  json["gateway"] = value.gateway.toString();
  json["subnet"] = value.subnet.toString();
  json["dns"] = value.dns.toString();
  String text;
  serializeJson(json, text);

  Preferences nvs;
  if (!nvs.begin("node-settings", false)) return false;
  const size_t size = nvs.putString("json", text);
  nvs.end();
  return size == text.length();
}

void addStatusFields(JsonDocument& response) {
  response["firmware"] = kFirmwareVersion;
  response["nodeId"] = nodeId();
  response["nodeName"] = config.nodeName;
  response["hostname"] = hostname() + ".local";
  response["configured"] = config.configured;
  response["networkMode"] = config.useStatic ? "static" : "dhcp";
  response["ssid"] = config.configured ? config.ssid : "";
  response["wifiConnected"] = WiFi.status() == WL_CONNECTED;
  response["ip"] = WiFi.status() == WL_CONNECTED
                       ? WiFi.localIP().toString()
                       : (config.useStatic ? config.ip.toString() : "");
  response["rssi"] = WiFi.status() == WL_CONNECTED ? WiFi.RSSI() : 0;
  response["sampleId"] = sampleId;
  response["sampling"] = false;
  response["samplingMode"] = "on-demand";
  response["duplicateRequestCacheSeconds"] =
      kSuccessfulSampleCacheMs / 1000UL;
  response["lastSampleDurationMs"] = lastSampleDurationMs;
  response["lastSampleAttemptAgeSeconds"] =
      haveCompletedSample ? (millis() - lastSampleAttemptMs) / 1000UL : 0;
  response["secretFingerprint"] = secretFingerprint();
  response["insideValid"] = inside.valid;
  response["insideFresh"] = inside.latestCycleOk;
  response["insideAgeSeconds"] =
      inside.valid ? (millis() - inside.atMs) / 1000UL : 0;
  response["insideFailures"] = inside.consecutiveFailures;
  response["outsideValid"] = outside.valid;
  response["outsideFresh"] = outside.latestCycleOk;
  response["outsideAgeSeconds"] =
      outside.valid ? (millis() - outside.atMs) / 1000UL : 0;
  response["outsideFailures"] = outside.consecutiveFailures;
  response["wifiDisconnects"] = wifiDisconnectCount;
  response["wifiReconnects"] = wifiReconnectCount;
}

void serialResponse(Stream& port, const bool ok, const char* message,
                    const char* reply, const bool includeStatus = true) {
  JsonDocument response;
  response["ok"] = ok;
  response["message"] = message;
  response["reply"] = reply;
  response["protocol"] = kSerialProtocol;
  if (includeStatus) addStatusFields(response);
  serializeJson(response, port);
  port.println();
  port.flush();
}

bool parseStaticAddress(JsonVariantConst data, const char* key,
                        IPAddress& destination) {
  return destination.fromString(String(data[key] | ""));
}

void processConfigure(JsonVariantConst data, Stream& port) {
  Configuration next;
  next.ssid = String(data["ssid"] | "");
  next.wifiPassword = String(data["wifiPassword"] | "");
  next.nodeName = String(data["nodeName"] | "");
  next.insideName = String(data["insideName"] | "");
  next.outsideName = String(data["outsideName"] | "");
  next.secret = String(data["secret"] | "");
  next.useStatic = data["useStatic"] | false;

  if (next.useStatic &&
      (!parseStaticAddress(data, "ip", next.ip) ||
       !parseStaticAddress(data, "gateway", next.gateway) ||
       !parseStaticAddress(data, "subnet", next.subnet) ||
       !parseStaticAddress(data, "dns", next.dns))) {
    serialResponse(port, false, "Invalid static IPv4 settings", "configure");
    return;
  }
  if (!validConfiguration(next)) {
    serialResponse(port, false,
                   "Invalid fields, Wi-Fi credentials, secret or network settings",
                   "configure");
    return;
  }

  next.configured = true;
  if (!persist(next)) {
    serialResponse(port, false, "NVS write failed", "configure");
    return;
  }
  config = next;
  serialResponse(port, true,
                 "Configuration saved and verified in NVS. The node will restart.",
                 "configure");
  restartAt = millis() + 3000;
}

void processSerial(const String& payload, Stream& port) {
  JsonDocument data;
  if (deserializeJson(data, payload)) {
    serialResponse(port, false, "Invalid JSON command", "invalid");
    return;
  }
  const String command = data["command"] | "";
  if (command == "hello") {
    serialResponse(port, true, "ESP32-C3 USB configuration interface ready", "hello");
  } else if (command == "configure") {
    processConfigure(data.as<JsonVariantConst>(), port);
  } else if (command == "status") {
    if (config.configured) ensureRecentSample();
    serialResponse(port, true, "Node status", "status");
  } else if (command == "factory-reset") {
    Preferences nvs;
    if (nvs.begin("node-settings", false)) {
      nvs.clear();
      nvs.end();
      serialResponse(port, true, "Configuration erased. Restarting.",
                     "factory-reset", false);
      restartAt = millis() + 800;
    } else {
      serialResponse(port, false, "Could not open NVS", "factory-reset");
    }
  } else {
    serialResponse(port, false,
                   "Expected command hello, configure, status or factory-reset",
                   "invalid");
  }
}

void pollSerial(Stream& port, String& buffer) {
  while (port.available() > 0) {
    const char character = static_cast<char>(port.read());
    if (character == '\r') continue;
    if (character == '\n') {
      if (!buffer.isEmpty()) processSerial(buffer, port);
      buffer = "";
    } else if (buffer.length() < kMaxCommandBytes) {
      buffer += character;
    } else {
      buffer = "";
      serialResponse(port, false, "Serial configuration message too long",
                     "invalid");
    }
  }
}

void pollSerial() {
  // The common C3 Super Mini uses native USB Serial/JTAG. Some compatible
  // boards expose UART0 through a USB-to-serial bridge instead. Supporting
  // both makes the same firmware configurable from either physical design.
  pollSerial(Serial, usbSerialBuffer);
  pollSerial(Serial0, uartSerialBuffer);
}

void serviceSerialReadyBeacon() {
  const uint32_t now = millis();
  if (now > 15000UL || (int32_t)(now - nextSerialReadyAt) < 0) return;
  nextSerialReadyAt = now + kSerialReadyIntervalMs;
  if (Serial) {
    serialResponse(Serial, true,
                   "ESP32-C3 USB configuration interface ready", "ready");
  }
  serialResponse(Serial0, true,
                 "ESP32-C3 UART configuration interface ready", "ready");
}

bool hexNibble(const char c, uint8_t& value) {
  if (c >= '0' && c <= '9') value = static_cast<uint8_t>(c - '0');
  else if (c >= 'a' && c <= 'f') value = static_cast<uint8_t>(c - 'a' + 10);
  else if (c >= 'A' && c <= 'F') value = static_cast<uint8_t>(c - 'A' + 10);
  else return false;
  return true;
}

bool decodeSecret(uint8_t key[32]) {
  if (!validSecret(config.secret)) return false;
  for (size_t i = 0; i < 32; ++i) {
    uint8_t high = 0;
    uint8_t low = 0;
    if (!hexNibble(config.secret[i * 2], high) ||
        !hexNibble(config.secret[i * 2 + 1], low)) {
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

String secretFingerprint() {
  if (!validSecret(config.secret)) return String();
  const mbedtls_md_info_t* info =
      mbedtls_md_info_from_type(MBEDTLS_MD_SHA256);
  if (info == nullptr) return String();
  uint8_t digest[32] = {};
  if (mbedtls_md(info,
                 reinterpret_cast<const unsigned char*>(config.secret.c_str()),
                 config.secret.length(), digest) != 0) {
    return String();
  }
  // Twelve hexadecimal characters identify the saved secret without revealing
  // the secret itself. The browser uses this only to recover a lost profile.
  return toHex(digest, 6);
}

bool hmacFor(const String& path, const String& nonce, String& output) {
  uint8_t key[32] = {};
  if (!decodeSecret(key)) return false;
  const String message = String("GET\n") + path + "\n" + nodeId() + "\n" +
                         nonce;
  const mbedtls_md_info_t* info =
      mbedtls_md_info_from_type(MBEDTLS_MD_SHA256);
  if (info == nullptr) return false;
  uint8_t digest[32] = {};
  if (mbedtls_md_hmac(info, key, sizeof(key),
                      reinterpret_cast<const unsigned char*>(message.c_str()),
                      message.length(), digest) != 0) {
    return false;
  }
  output = toHex(digest, sizeof(digest));
  return true;
}

bool constantTimeEqual(const String& first, const String& second) {
  if (first.length() != second.length()) return false;
  uint8_t difference = 0;
  for (size_t i = 0; i < first.length(); ++i) {
    difference |= static_cast<uint8_t>(first[i] ^ second[i]);
  }
  return difference == 0;
}

bool validNonce(const String& nonce) {
  if (nonce.length() != 32) return false;
  for (size_t i = 0; i < nonce.length(); ++i) {
    uint8_t ignored = 0;
    if (!hexNibble(nonce[i], ignored)) return false;
  }
  return true;
}

bool nonceSeen(const String& nonce) {
  for (const String& known : recentNonces) {
    if (known == nonce) return true;
  }
  return false;
}

void rememberNonce(const String& nonce) {
  recentNonces[nonceCursor] = nonce;
  nonceCursor = (nonceCursor + 1) % kRememberedNonces;
}

void sendJson(JsonDocument& json, const int status = 200) {
  String body;
  serializeJson(json, body);
  server.sendHeader("Cache-Control", "no-store");
  server.sendHeader("Connection", "close");
  server.sendHeader("X-Content-Type-Options", "nosniff");
  server.send(status, "application/json", body);
}

void sendAuthError(const char* message) {
  JsonDocument json;
  json["error"] = message;
  sendJson(json, 401);
}

bool authorized() {
  const String requestId = server.header("X-Node-Id");
  const String nonce = server.header("X-Nonce");
  const String signature = server.header("X-Signature");
  if (requestId != nodeId() || !validNonce(nonce) || nonceSeen(nonce) ||
      signature.length() != 64) {
    sendAuthError("Invalid node authentication headers");
    return false;
  }
  String expected;
  if (!hmacFor(server.uri(), nonce, expected) ||
      !constantTimeEqual(expected, signature)) {
    sendAuthError("Signature verification failed");
    return false;
  }
  rememberNonce(nonce);
  return true;
}

bool plausible(const float temperature, const float humidity) {
  return isfinite(temperature) && isfinite(humidity) && temperature >= -40 &&
         temperature <= 80 && humidity >= 0 && humidity <= 100;
}

void prepareDhtLine(const char* label, const int pin) {
  pinMode(pin, INPUT_PULLUP);
  delay(3);
  Serial.printf("%s GPIO%d idle=%s\n", label, pin,
                digitalRead(pin) == HIGH ? "HIGH" : "LOW");
}

bool readOne(DHT& dht, Sample& reading, const char* label) {
  // Match the simple sequence used by the earlier working node. The humidity
  // call performs the physical DHT transaction; the temperature call reuses
  // the same frame inside the Adafruit library.
  const float humidity = dht.readHumidity();
  const float temperature = dht.readTemperature();
  if (!plausible(temperature, humidity)) {
    Serial.printf("%s read failed: temperature=%s humidity=%s\n", label,
                  isfinite(temperature) ? String(temperature, 1).c_str() : "NaN",
                  isfinite(humidity) ? String(humidity, 1).c_str() : "NaN");
    return false;
  }
  reading.temperature = temperature;
  reading.humidity = humidity;
  reading.atMs = millis();
  reading.valid = true;
  reading.latestCycleOk = true;
  reading.consecutiveFailures = 0;
  Serial.printf("%s OK: %.1f C, %.1f %%\n", label, temperature, humidity);
  return true;
}

void takeSample() {
  const uint32_t startedAt = millis();
  if ((int32_t)(dhtReadyAt - millis()) > 0) {
    delay(dhtReadyAt - millis());
  }

  inside.latestCycleOk = false;
  outside.latestCycleOk = false;
  prepareDhtLine("DHT inside", kInsidePin);
  prepareDhtLine("DHT outside", kOutsidePin);

  for (uint8_t attemptNumber = 1; attemptNumber <= kDhtAttempts;
       ++attemptNumber) {
    Serial.printf("On-demand DHT sample attempt %u/%u\n", attemptNumber,
                  kDhtAttempts);
    if (!inside.latestCycleOk) {
      readOne(dhtInside, inside, "DHT inside");
    }
    if (!outside.latestCycleOk) {
      readOne(dhtOutside, outside, "DHT outside");
    }
    if (inside.latestCycleOk && outside.latestCycleOk) break;
    if (attemptNumber < kDhtAttempts) delay(kDhtRetryMs);
  }

  if (!inside.latestCycleOk && inside.consecutiveFailures < 0xFFFFU) {
    ++inside.consecutiveFailures;
  }
  if (!outside.latestCycleOk && outside.consecutiveFailures < 0xFFFFU) {
    ++outside.consecutiveFailures;
  }

  ++sampleId;
  haveCompletedSample = true;
  lastSampleAttemptMs = millis();
  lastSampleDurationMs = millis() - startedAt;
  Serial.printf(
      "On-demand sample %lu complete in %lums: GPIO4=%s age=%lus; "
      "GPIO5=%s age=%lus\n",
      static_cast<unsigned long>(sampleId),
      static_cast<unsigned long>(lastSampleDurationMs),
      inside.latestCycleOk ? "OK" : (inside.valid ? "LAST-GOOD" : "NO-DATA"),
      static_cast<unsigned long>(inside.valid ? (millis() - inside.atMs) / 1000UL : 0),
      outside.latestCycleOk ? "OK" : (outside.valid ? "LAST-GOOD" : "NO-DATA"),
      static_cast<unsigned long>(outside.valid ? (millis() - outside.atMs) / 1000UL : 0));
}

void ensureRecentSample() {
  lastResponseUsedCache = false;
  if (haveCompletedSample) {
    const uint32_t ageMs = millis() - lastSampleAttemptMs;
    const bool complete = inside.latestCycleOk && outside.latestCycleOk;
    const uint32_t cacheMs =
        complete ? kSuccessfulSampleCacheMs : kFailedSampleCacheMs;
    // Successful reads are reused for the fixed 30-second duplicate-request
    // window. Failed/partial attempts get only a short cooldown so a later
    // station retry can request another physical DHT transaction.
    if (ageMs < cacheMs && (inside.valid || outside.valid || complete)) {
      lastResponseUsedCache = true;
      Serial.printf("HTTP request: returning cached sample %lu (%lus old)\n",
                    static_cast<unsigned long>(sampleId),
                    static_cast<unsigned long>(ageMs / 1000UL));
      return;
    }
  }

  Serial.println("HTTP/USB request: taking a new DHT sample");
  takeSample();
}

void addSensor(JsonObject object, const Sample& sample) {
  const uint32_t ageSeconds =
      sample.valid ? (millis() - sample.atMs) / 1000UL : 0;
  object["valid"] = sample.valid;
  object["fresh"] = sample.valid && sample.latestCycleOk;
  object["last_attempt_ok"] = sample.latestCycleOk;
  object["consecutive_failures"] = sample.consecutiveFailures;
  object["age_s"] = ageSeconds;
  if (sample.valid) {
    object["temperature_c"] = sample.temperature;
    object["humidity_percent"] = sample.humidity;
  }
}

void handleReadings() {
  if (!authorized()) return;
  ensureRecentSample();
  JsonDocument json;
  json["schema"] = 2;
  json["firmware"] = kFirmwareVersion;
  json["node_id"] = nodeId();
  json["node"] = config.nodeName;
  json["hostname"] = hostname() + ".local";
  json["sample_id"] = sampleId;
  json["sampling"] = false;
  json["sampling_mode"] = "on-demand";
  json["sample_cached"] = lastResponseUsedCache;
  json["sample_duration_ms"] = lastSampleDurationMs;
  json["sample_age_s"] =
      haveCompletedSample ? (millis() - lastSampleAttemptMs) / 1000UL : 0;
  json["duplicate_request_cache_s"] =
      kSuccessfulSampleCacheMs / 1000UL;
  json["uptime_s"] = millis() / 1000UL;
  json["rssi_dbm"] = WiFi.RSSI();
  json["wifi_disconnects"] = wifiDisconnectCount;
  json["wifi_reconnects"] = wifiReconnectCount;
  addSensor(json["inside"].to<JsonObject>(), inside);
  addSensor(json["outside"].to<JsonObject>(), outside);
  sendJson(json);
}

void handleHealth() {
  if (!authorized()) return;
  JsonDocument json;
  json["schema"] = 2;
  json["firmware"] = kFirmwareVersion;
  json["node_id"] = nodeId();
  json["node"] = config.nodeName;
  json["hostname"] = hostname() + ".local";
  json["network_mode"] = config.useStatic ? "static" : "dhcp";
  json["ip"] = WiFi.localIP().toString();
  json["gateway"] = WiFi.gatewayIP().toString();
  json["uptime_s"] = millis() / 1000UL;
  json["rssi_dbm"] = WiFi.RSSI();
  json["sample_id"] = sampleId;
  json["wifi_disconnects"] = wifiDisconnectCount;
  json["wifi_reconnects"] = wifiReconnectCount;
  sendJson(json);
}

void stopMdns() {
  if (!mdnsStarted) return;
  MDNS.end();
  mdnsStarted = false;
}

void stopNetworkServices() {
  stopMdns();
  if (serverStarted) {
    server.stop();
    serverStarted = false;
  }
}

void startNetworkServices() {
  if (WiFi.status() != WL_CONNECTED) return;
  WiFi.setSleep(true);
  if (!serverStarted) {
    server.begin();
    serverStarted = true;
  }

  if (!mdnsStarted && MDNS.begin(hostname().c_str())) {
    const String id = nodeId();
    MDNS.addService("http", "tcp", 80);
    MDNS.addService("epaper-node", "tcp", 80);
    MDNS.addServiceTxt("epaper-node", "tcp", "id", id.c_str());
    MDNS.addServiceTxt("epaper-node", "tcp", "name",
                       config.nodeName.c_str());
    MDNS.addServiceTxt("epaper-node", "tcp", "version", kFirmwareVersion);
    mdnsStarted = true;
  }

  static IPAddress announced;
  if (announced != WiFi.localIP()) {
    announced = WiFi.localIP();
    Serial.printf("Sensor node ready: %s, %s.local, IP %s\n",
                  config.nodeName.c_str(), hostname().c_str(),
                  WiFi.localIP().toString().c_str());
  }
}

void startWiFi() {
  if (!config.configured) {
    Serial.println(
        "Not configured. Connect USB and use the project website > Sensor Node Setup.");
    return;
  }
  stopNetworkServices();
  WiFi.persistent(false);
  WiFi.setHostname(hostname().c_str());
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(false);
  if (config.useStatic &&
      !WiFi.config(config.ip, config.gateway, config.subnet, config.dns)) {
    Serial.println("Static IPv4 configuration failed");
    return;
  }
  WiFi.disconnect(false, false);
  WiFi.begin(config.ssid.c_str(), config.wifiPassword.c_str());
  lastWifiAttempt = millis();
  Serial.printf("Joining Wi-Fi using %s; hostname %s.local\n",
                config.useStatic ? "static IPv4" : "DHCP",
                hostname().c_str());
}
}  // namespace

void setup() {
  Serial.setRxBufferSize(4096);
  Serial0.setRxBufferSize(4096);
  Serial.begin(115200);
  Serial0.begin(115200);
  Serial.setTimeout(100);
  Serial0.setTimeout(100);
  delay(500);
  Serial.printf("ESP32-C3 weather sensor node v%s\n", kFirmwareVersion);
  loadConfig();
  dhtInside.begin();
  dhtOutside.begin();
  dhtReadyAt = millis() + kDhtStartupDelayMs;
  nextSerialReadyAt = millis() + 400;

  const char* headers[] = {"X-Node-Id", "X-Nonce", "X-Signature"};
  server.collectHeaders(headers, 3);
  server.on("/api/v1/readings", HTTP_GET, handleReadings);
  server.on("/api/v1/health", HTTP_GET, handleHealth);
  server.onNotFound([]() {
    JsonDocument json;
    json["error"] = "Not found";
    sendJson(json, 404);
  });
  startWiFi();
}

void loop() {
  pollSerial();
  serviceSerialReadyBeacon();
  if (restartAt != 0 && (int32_t)(millis() - restartAt) >= 0) {
    ESP.restart();
  }

  if (config.configured) {
    const bool connected = WiFi.status() == WL_CONNECTED;
    if (connected) {
      if (!wasConnected) {
        wasConnected = true;
        ++wifiReconnectCount;
        // WebServer sockets and mDNS must be recreated after every Wi-Fi
        // reconnect. Keeping the old serverStarted flag caused the node to
        // answer only until the first transient disconnect.
        stopNetworkServices();
        startNetworkServices();
        Serial.printf("Wi-Fi connected: %s, IP %s\n", config.ssid.c_str(),
                      WiFi.localIP().toString().c_str());
      } else {
        startNetworkServices();
      }
      if (serverStarted) server.handleClient();
    } else {
      if (wasConnected) {
        wasConnected = false;
        ++wifiDisconnectCount;
        stopNetworkServices();
        Serial.printf("Wi-Fi disconnected; disconnect count %lu\n",
                      static_cast<unsigned long>(wifiDisconnectCount));
      }
      if (millis() - lastWifiAttempt >= kReconnectMs) {
        Serial.println("Retrying Wi-Fi connection and rebuilding services");
        startWiFi();
      }
    }
  }
  delay(3);
}
