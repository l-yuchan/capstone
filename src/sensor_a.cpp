#include <Arduino.h>
#include <Wire.h>
#include "system_config.h"
#include "telemetry.h"
#include "level_estimator.h"

// Preserved from tripleDist.txt; index order: high, low, main.
constexpr uint8_t TRIG_PINS[] = {9, 11, 13};
constexpr uint8_t ECHO_PINS[] = {8, 10, 12};
constexpr uint8_t SAMPLE_COUNT = 5;
constexpr unsigned long ECHO_TIMEOUT_US = 30000;
uint16_t sequence = 0;

bool measureMedian(uint8_t sensor, uint16_t &median) {
  uint16_t distances[SAMPLE_COUNT] = {};
  bool valid = true;
  for (uint8_t sample = 0; sample < SAMPLE_COUNT; ++sample) {
    digitalWrite(TRIG_PINS[sensor], LOW);
    delayMicroseconds(2);
    digitalWrite(TRIG_PINS[sensor], HIGH);
    delayMicroseconds(10);
    digitalWrite(TRIG_PINS[sensor], LOW);
    const unsigned long duration =
        pulseIn(ECHO_PINS[sensor], HIGH, ECHO_TIMEOUT_US);
    const uint16_t mm = duration * 0.343f / 2.0f;
    if (duration == 0 || !validSonarMm(mm)) valid = false;
    distances[sample] = mm;
    delay(60);
  }
  if (!valid) return false;
  for (uint8_t i = 1; i < SAMPLE_COUNT; ++i) {
    const uint16_t value = distances[i];
    uint8_t j = i;
    while (j > 0 && distances[j - 1] > value) {
      distances[j] = distances[j - 1];
      --j;
    }
    distances[j] = value;
  }
  median = distances[SAMPLE_COUNT / 2];
  return true;
}

void setup() {
  Serial.begin(115200);
  if (!Config::PH_ONLY) {
    for (uint8_t i = 0; i < 3; ++i) {
      pinMode(TRIG_PINS[i], OUTPUT);
      pinMode(ECHO_PINS[i], INPUT);
      digitalWrite(TRIG_PINS[i], LOW);
    }
  }
  Wire.begin();  // A is master, B receives.
  Wire.setWireTimeout(25000, true);
}

void loop() {
  uint8_t frame[FRAME_SIZE] = {0xa5, 1};
  put16(frame + 2, ++sequence);
  if (!Config::PH_ONLY) {
    for (uint8_t i = 0; i < 3; ++i) {
      uint16_t mm = 0;
      if (measureMedian(i, mm)) frame[4] |= (1 << i);
      put16(frame + 7 + i * 2, mm);
    }
  }
  uint16_t samples[10];
  bool phValid = true;
  for (uint8_t i = 0; i < 10; ++i) {
    samples[i] = analogRead(A0);
    if (samples[i] <= 1 || samples[i] >= 1022) phValid = false;
    delay(10);
  }
  for (uint8_t i = 1; i < 10; ++i) {
    uint16_t v = samples[i];
    uint8_t j = i;
    while (j > 0 && samples[j - 1] > v) {
      samples[j] = samples[j - 1];
      --j;
    }
    samples[j] = v;
  }
  uint32_t sum = 0;
  for (uint8_t i = 2; i < 8; ++i) sum += samples[i];
  float volts = sum * Config::ADC_VREF / (6.0f * 1023.0f);
  float ph = Config::PH_SLOPE * volts + Config::PH_OFFSET;
  if (phValid && ph >= 0 && ph <= 14) {
    frame[4] |= 8;
    put16(frame + 5, uint16_t(ph * 100 + 0.5f));
  }
  frame[FRAME_SIZE - 1] = checksum(frame);
  Wire.beginTransmission(Config::ADDRESS);
  Wire.write(frame, FRAME_SIZE);
  uint8_t status = Wire.endTransmission();
  Serial.print(F("seq=")); Serial.print(sequence);
  Serial.print(F(" valid=")); Serial.print(frame[4], HEX);
  Serial.print(F(" V=")); Serial.print(volts, 3);
  Serial.print(F(" pH=")); Serial.print(ph, 2);
  Serial.print(F(" mm(high,low,main)="));
  for (uint8_t i = 0; i < 3; ++i) {
    Serial.print(get16(frame + 7 + 2 * i)); Serial.print(' ');
  }
  Serial.print(F(" I2C=")); Serial.println(status);
  if (Config::PH_ONLY) delay(900);  // Keep frames roughly one second apart.
}
