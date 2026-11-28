// SPDX-License-Identifier: MIT
// Independent ESP32-C3 dual DHT11 node: USB-only provisioning, static IPv4,
// authenticated read-only HTTP endpoints. No SoftAP, DHCP, or web config API.
#include <Arduino.h>
#include <ArduinoJson.h>
#include <DHT.h>
#include <Preferences.h>
#include <WebServer.h>
#include <WiFi.h>
#include <esp_system.h>
#include <math.h>

namespace {
constexpr int kInsidePin = 4;
constexpr int kOutsidePin = 5;
constexpr uint8_t kDhtAttempts = 4;
constexpr uint32_t kSampleCacheMs = 30000;
constexpr uint32_t kReconnectMs = 10000;
constexpr size_t kMaxCommandBytes = 1600;

struct Configuration {
  String ssid, wifiPassword, apiPassword;
  String nodeName = "Greenhouse";
  String insideName = "Inside";
  String outsideName = "Outside";
  String apiUser = "station";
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
  bool fresh = false;
};
Sample inside, outside;
DHT dhtInside(kInsidePin, DHT11), dhtOutside(kOutsidePin, DHT11);
WebServer server(80);
bool serverStarted = false;
uint32_t lastWifiAttempt = 0, lastSample = 0, sampleId = 0;
bool haveSample = false;
String serialBuffer;

bool printable(const String& value, size_t maxLen, bool allowEmpty = false) {
  if (value.length() > maxLen || (!allowEmpty && value.isEmpty())) return false;
  for (size_t i = 0; i < value.length(); ++i) {
    const uint8_t c = static_cast<uint8_t>(value[i]);
    if (c < 32 || c == 127) return false;
  }
  return true;
}

uint32_t addressNumber(const IPAddress& address) {
  return (uint32_t(address[0]) << 24) | (uint32_t(address[1]) << 16) |
         (uint32_t(address[2]) << 8) | address[3];
}
bool validNetwork(const Configuration& n) {
  const uint32_t ip = addressNumber(n.ip), gw = addressNumber(n.gateway);
  const uint32_t mask = addressNumber(n.subnet);
  const uint32_t inverse = ~mask;
  if (!mask || !inverse || (inverse & (inverse + 1)) != 0) return false;
  if ((ip & mask) != (gw & mask)) return false;
  if ((ip & inverse) == 0 || (ip & inverse) == inverse) return false;
  if (n.ip == n.gateway || n.ip[0] >= 224 || n.ip[0] == 0) return false;
  // Station clients only accept RFC1918 addresses, match that policy here.
  const uint8_t first = n.ip[0], second = n.ip[1];
  return first == 10 || (first == 172 && second >= 16 && second <= 31) ||
         (first == 192 && second == 168);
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
  config.apiUser = String(json["apiUser"] | "station");
  config.apiPassword = String(json["apiPassword"] | "");
  IPAddress parsed;
  if (parsed.fromString(String(json["ip"] | ""))) config.ip = parsed;
  if (parsed.fromString(String(json["gateway"] | ""))) config.gateway = parsed;
  if (parsed.fromString(String(json["subnet"] | ""))) config.subnet = parsed;
  if (parsed.fromString(String(json["dns"] | ""))) config.dns = parsed;
  config.configured = printable(config.ssid, 32) &&
                      printable(config.wifiPassword, 63, true) &&
                      printable(config.nodeName, 24) &&
                      printable(config.apiUser, 20) &&
                      printable(config.apiPassword, 64) &&
                      config.apiPassword.length() >= 12 && validNetwork(config);
}

bool persist(const Configuration& n) {
  JsonDocument json;
  json["ssid"] = n.ssid;
  json["wifiPassword"] = n.wifiPassword;
  json["nodeName"] = n.nodeName;
  json["insideName"] = n.insideName;
  json["outsideName"] = n.outsideName;
  json["apiUser"] = n.apiUser;
  json["apiPassword"] = n.apiPassword;
  json["ip"] = n.ip.toString();
  json["gateway"] = n.gateway.toString();
  json["subnet"] = n.subnet.toString();
  json["dns"] = n.dns.toString();
  String text; serializeJson(json, text);
  Preferences nvs;
  if (!nvs.begin("node-settings", false)) return false;
  const size_t size = nvs.putString("json", text);
  nvs.end();
  return size == text.length();
}

void serialResponse(bool ok, const char* message) {
  JsonDocument response;
  response["ok"] = ok;
  response["message"] = message;
  if (ok) { response["node"] = config.nodeName; response["ip"] = config.ip.toString(); }
  serializeJson(response, Serial);
  Serial.println();
  Serial.flush();
}

void processSerial(const String& payload) {
  JsonDocument data;
  if (deserializeJson(data, payload) || String(data["command"] | "") != "configure") {
    serialResponse(false, "Expected JSON with command=configure"); return;
  }
  Configuration next;
  next.ssid = String(data["ssid"] | "");
  next.wifiPassword = String(data["wifiPassword"] | "");
  next.nodeName = String(data["nodeName"] | "");
  next.insideName = String(data["insideName"] | "");
  next.outsideName = String(data["outsideName"] | "");
  next.apiUser = String(data["apiUser"] | "station");
  next.apiPassword = String(data["apiPassword"] | "");
  if (!next.ip.fromString(String(data["ip"] | "")) ||
      !next.gateway.fromString(String(data["gateway"] | "")) ||
      !next.subnet.fromString(String(data["subnet"] | "")) ||
      !next.dns.fromString(String(data["dns"] | ""))) {
    serialResponse(false, "Invalid IPv4 settings"); return;
  }
  if (!printable(next.ssid, 32) || !printable(next.wifiPassword, 63, true) ||
      !printable(next.nodeName, 24) || !printable(next.insideName, 24) ||
      !printable(next.outsideName, 24) || !printable(next.apiUser, 20) ||
      !printable(next.apiPassword, 64) || next.apiPassword.length() < 12 ||
      !validNetwork(next)) {
    serialResponse(false, "Invalid fields, credentials or static IPv4 subnet"); return;
  }
  next.configured = true;
  if (!persist(next)) { serialResponse(false, "NVS write failed"); return; }
  config = next;
  serialResponse(true, "Configuration saved. Restarting with STATIC IPv4; Wi-Fi AP disabled.");
  delay(800);
  ESP.restart();
}

void pollSerial() {
  while (Serial.available() > 0) {
    const char ch = static_cast<char>(Serial.read());
    if (ch == '\r') continue;
    if (ch == '\n') {
      if (!serialBuffer.isEmpty()) processSerial(serialBuffer);
      serialBuffer = "";
    } else if (serialBuffer.length() < kMaxCommandBytes) {
      serialBuffer += ch;
    } else {
      serialBuffer = "";
      serialResponse(false, "Serial configuration message too long");
    }
  }
}

void jsonResponse(JsonDocument& json) {
  String body; serializeJson(json, body);
  server.sendHeader("Cache-Control", "no-store");
  server.sendHeader("X-Content-Type-Options", "nosniff");
  server.send(200, "application/json", body);
}
bool authorized() {
  if (server.authenticate(config.apiUser.c_str(), config.apiPassword.c_str())) return true;
  server.requestAuthentication(BASIC_AUTH, "Sensor Node API");
  return false;
}
bool plausible(float t, float h) {
  return isfinite(t) && isfinite(h) && t >= -40 && t <= 80 && h >= 0 && h <= 100;
}
void attempt(DHT& dht, Sample& reading) {
  const float humidity = dht.readHumidity();
  const float temperature = dht.readTemperature();
  if (!plausible(temperature, humidity)) return;
  reading.temperature = temperature;
  reading.humidity = humidity;
  reading.atMs = millis();
  reading.fresh = true;
}
void readSensors() {
  if (haveSample && millis() - lastSample < kSampleCacheMs) return;
  inside.fresh = false;
  outside.fresh = false;
  for (uint8_t i = 0; i < kDhtAttempts; ++i) {
    if (!inside.fresh) attempt(dhtInside, inside);
    if (!outside.fresh) attempt(dhtOutside, outside);
    if (inside.fresh && outside.fresh) break;
    if (i + 1 < kDhtAttempts) delay(2200); // Adafruit DHT minimum read interval
  }
  lastSample = millis();
  haveSample = true;
  ++sampleId;
  Serial.printf("Sensor sample %lu: GPIO4=%s GPIO5=%s\n", (unsigned long)sampleId,
                inside.fresh ? "OK" : "unavailable", outside.fresh ? "OK" : "unavailable");
}
void addSensor(JsonObject obj, const Sample& sample) {
  obj["valid"] = sample.fresh;
  obj["fresh"] = sample.fresh;
  if (sample.fresh) {
    obj["temperature_c"] = sample.temperature;
    obj["humidity_percent"] = sample.humidity;
    obj["age_s"] = (millis() - sample.atMs) / 1000;
  }
}
void handleReadings() {
  if (!authorized()) return;
  readSensors();
  JsonDocument json;
  json["schema"] = 1;
  json["node"] = config.nodeName;
  json["sample_id"] = sampleId;
  json["uptime_s"] = millis() / 1000;
  json["rssi_dbm"] = WiFi.RSSI();
  addSensor(json["inside"].to<JsonObject>(), inside);
  addSensor(json["outside"].to<JsonObject>(), outside);
  jsonResponse(json);
}
void handleHealth() {
  if (!authorized()) return;
  JsonDocument json;
  json["schema"] = 1;
  json["node"] = config.nodeName;
  json["network_mode"] = "static";
  json["ip"] = WiFi.localIP().toString();
  json["gateway"] = WiFi.gatewayIP().toString();
  json["uptime_s"] = millis() / 1000;
  jsonResponse(json);
}
void startWiFi() {
  if (!config.configured) {
    Serial.println("Not configured. Connect USB and use the project website > Sensor Node Setup.");
    return;
  }
  WiFi.setHostname("esp32-weather-node");
  WiFi.mode(WIFI_STA);
  if (!WiFi.config(config.ip, config.gateway, config.subnet, config.dns)) {
    Serial.println("Static IPv4 configuration failed. Check USB provisioning.");
    return;
  }
  WiFi.begin(config.ssid.c_str(), config.wifiPassword.c_str());
  Serial.print("Joining Wi-Fi in STATIC mode, configured IP ");
  Serial.println(config.ip);
}
} // namespace

void setup() {
  Serial.begin(115200);
  Serial.setTimeout(100);
  delay(500);
  Serial.println("ESP32-C3 weather sensor node v4.3 (USB provisioning, no AP)");
  loadConfig();
  dhtInside.begin();
  dhtOutside.begin();
  delay(2500);
  server.on("/api/v1/readings", HTTP_GET, handleReadings);
  server.on("/api/v1/health", HTTP_GET, handleHealth);
  server.onNotFound([]() { server.send(404, "text/plain", "Not found"); });
  startWiFi();
}
void loop() {
  pollSerial(); // USB-only provisioning even if Wi-Fi cannot connect.
  if (config.configured) {
    if (WiFi.status() == WL_CONNECTED) {
      if (!serverStarted) {
        WiFi.setSleep(true);
        server.begin();
        serverStarted = true;
        Serial.printf("Sensor node ready: %s, IP %s (API read-only)\n",
                      config.nodeName.c_str(), WiFi.localIP().toString().c_str());
      }
      server.handleClient();
    } else if (millis() - lastWifiAttempt >= kReconnectMs) {
      lastWifiAttempt = millis();
      WiFi.reconnect();
    }
  }
  delay(3);
}
