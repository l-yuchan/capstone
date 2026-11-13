#pragma once
#include <stdint.h>
#include <string.h>

constexpr uint8_t HIGH = 1, LOW = 0, OUTPUT = 1, BIN = 2;
struct __FlashStringHelper;
#define F(value) reinterpret_cast<const __FlashStringHelper *>(value)
extern uint32_t testNow;
inline uint32_t millis() { return testNow; }
inline void digitalWrite(uint8_t, uint8_t) {}
inline void pinMode(uint8_t, uint8_t) {}
inline void noInterrupts() {}
inline void interrupts() {}
struct TestSerial {
  char command = 0;
  void begin(unsigned long) {}
  bool available() { return command != 0; }
  char read() { char result = command; command = 0; return result; }
  template <typename T> void print(T) {}
  template <typename T> void print(T, int) {}
  template <typename T> void println(T) {}
};
extern TestSerial Serial;
