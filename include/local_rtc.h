#pragma once
#include <Arduino.h>

// DS3231 on a PRIVATE software I2C bus: SDA=A0, SCL=A1.
// Hardware Wire remains a slave of sensor A; no multi-master contention.
class LocalRtc {
  static constexpr uint8_t SDA_PIN = A0, SCL_PIN = A1;
  bool ok = true;
  void low(uint8_t pin) { digitalWrite(pin, LOW); pinMode(pin, OUTPUT); }
  void release(uint8_t pin) { pinMode(pin, INPUT_PULLUP); }
  void clockLow() { low(SCL_PIN); delayMicroseconds(5); }
  void clockHigh() {
    release(SCL_PIN);
    const uint32_t start = micros();
    while (!digitalRead(SCL_PIN) && uint32_t(micros() - start) < 2000) {}
    if (!digitalRead(SCL_PIN)) ok = false;
    delayMicroseconds(5);
  }
  void start() {
    release(SDA_PIN); clockHigh();
    if (!digitalRead(SDA_PIN)) ok = false;
    low(SDA_PIN); delayMicroseconds(5); clockLow();
  }
  void stop() { low(SDA_PIN); clockHigh(); release(SDA_PIN); delayMicroseconds(5); }
  bool write(uint8_t value) {
    for (uint8_t i = 0; i < 8; ++i) {
      if (value & 0x80) release(SDA_PIN); else low(SDA_PIN);
      clockHigh(); clockLow(); value <<= 1;
    }
    release(SDA_PIN); clockHigh();
    const bool ack = !digitalRead(SDA_PIN);
    clockLow(); return ok && ack;
  }
  uint8_t read(bool ack) {
    uint8_t value = 0;
    release(SDA_PIN);
    for (uint8_t i = 0; i < 8; ++i) {
      clockHigh(); value = (value << 1) | digitalRead(SDA_PIN); clockLow();
    }
    if (ack) low(SDA_PIN); else release(SDA_PIN);
    clockHigh(); clockLow(); release(SDA_PIN);
    return value;
  }
  bool registers(uint8_t reg, uint8_t *data, uint8_t count) {
    ok = true; start();
    if (!write(0xd0) || !write(reg)) { stop(); return false; }
    start();
    if (!write(0xd1)) { stop(); return false; }
    for (uint8_t i = 0; i < count; ++i) data[i] = read(i + 1 < count);
    stop(); return ok;
  }
  static bool bcd(uint8_t value, uint8_t max, uint8_t &result) {
    result = (value >> 4) * 10 + (value & 15);
    return (value & 15) <= 9 && (value >> 4) <= 9 && result <= max;
  }
  bool store(uint8_t reg, const uint8_t *data, uint8_t count) {
    ok = true; start();
    bool success = write(0xd0) && write(reg);
    for (uint8_t i = 0; success && i < count; ++i) success = write(data[i]);
    stop(); return success && ok;
  }
public:
  bool adjust(uint8_t h, uint8_t m, uint8_t s) {
    if (h > 23 || m > 59 || s > 59) return false;
    uint8_t data[3] = {uint8_t((s / 10) * 16 + s % 10),
                       uint8_t((m / 10) * 16 + m % 10),
                       uint8_t((h / 10) * 16 + h % 10)};
    uint8_t control, status;
    if (!store(0, data, 3) || !registers(0x0e, &control, 1) ||
        !registers(0x0f, &status, 1)) return false;
    control &= 0x7f; status &= 0x7f; // enable oscillator; acknowledge explicit time setting
    return store(0x0e, &control, 1) && store(0x0f, &status, 1);
  }
  void begin() { release(SDA_PIN); release(SCL_PIN); }
  bool seconds(uint32_t &result) {
    // Recover an interrupted transaction (e.g. MCU watchdog reset).
    ok = true; release(SDA_PIN);
    for (uint8_t i = 0; i < 9 && !digitalRead(SDA_PIN); ++i) {
      clockLow(); clockHigh();
    }
    stop();
    uint8_t data[3], status, s, m, h;
    if (!registers(0x0f, &status, 1) || (status & 0x80) ||
        !registers(0, data, 3) || !bcd(data[0], 59, s) ||
        !bcd(data[1], 59, m) || (data[2] & 0x80)) return false;
    if (data[2] & 0x40) {
      if (!bcd(data[2] & 0x1f, 12, h) || h == 0) return false;
      h = h % 12 + ((data[2] & 0x20) ? 12 : 0);
    } else if (!bcd(data[2], 23, h)) return false;
    result = uint32_t(h) * 3600 + uint16_t(m) * 60 + s;
    return true;
  }
};
