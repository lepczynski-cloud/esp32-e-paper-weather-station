// SPDX-License-Identifier: GPL-3.0-only

#include "local_sensor.h"

#include <Arduino.h>
#include <DHT.h>
#include <math.h>
#include <time.h>

#include "app_config.h"
#include "board_pins.h"

namespace {

DHT dht(BoardPins::kDhtData, DHT11);
LocalSensor::ServiceCallback serviceCallback = nullptr;

void cooperativeDelay(const uint32_t durationMs) {
  const uint32_t startedAt = millis();
  while (millis() - startedAt < durationMs) {
    if (serviceCallback != nullptr) serviceCallback();
    delay(20);
  }
}

bool valuesPlausible(const float temperature, const float humidity) {
  // Deliberately wider than the nominal DHT11 range so a real cold reading is
  // not rejected merely because a clone sensor exceeds the data-sheet range.
  return !isnan(temperature) && !isnan(humidity) && temperature >= -40.0f &&
         temperature <= 80.0f && humidity >= 0.0f && humidity <= 100.0f;
}

void printLineState() {
  pinMode(BoardPins::kDhtData, INPUT_PULLUP);
  delay(3);
  Serial.print(F("DHT11 GPIO "));
  Serial.print(BoardPins::kDhtData);
  Serial.print(F(" idle="));
  Serial.println(digitalRead(BoardPins::kDhtData) == HIGH ? F("HIGH")
                                                          : F("LOW (check VCC/GND/DATA/pull-up)"));
}

}  // namespace

namespace LocalSensor {

void setServiceCallback(const ServiceCallback callback) {
  serviceCallback = callback;
}

void begin() {
  Serial.print(F("Local DHT11 on GPIO "));
  Serial.println(BoardPins::kDhtData);
  printLineState();
  dht.begin();
}

SensorReading readWithRetries() {
  SensorReading result = SensorData::invalidReading();

  printLineState();

  for (uint8_t attempt = 1; attempt <= AppConfig::kDhtReadAttempts; ++attempt) {
    Serial.print(F("Local DHT11 attempt "));
    Serial.print(attempt);
    Serial.print('/');
    Serial.println(AppConfig::kDhtReadAttempts);

    // Use the same public calls as the original Arduino sketch. The first
    // call reads one physical packet. The temperature call reuses that packet.
    // Retries are more than two seconds apart, so each retry is a new read.
    const float humidity = dht.readHumidity();
    const float temperature = dht.readTemperature();

    if (valuesPlausible(temperature, humidity)) {
      result.temperatureC = temperature;
      result.humidityPercent = humidity;
      const time_t now = time(nullptr);
      result.updatedAtEpoch = now > 1000000000 ? now : 0;
      result.valid = true;
      result.fresh = true;

      Serial.print(F("Local DHT11 OK: "));
      Serial.print(temperature, 1);
      Serial.print(F(" C, "));
      Serial.print(humidity, 1);
      Serial.println(F(" %"));
      return result;
    }

    Serial.print(F("Local DHT11 failed: temp="));
    if (isnan(temperature)) Serial.print(F("NaN")); else Serial.print(temperature, 1);
    Serial.print(F(", hum="));
    if (isnan(humidity)) Serial.println(F("NaN")); else Serial.println(humidity, 1);

    if (attempt < AppConfig::kDhtReadAttempts) {
      cooperativeDelay(AppConfig::kDhtRetryDelayMs);
    }
  }

  return result;
}

}  // namespace LocalSensor
