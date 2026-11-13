#pragma once
#include <stdint.h>
struct WireStub {
  uint8_t bytes[32] = {};
  uint8_t count = 0, position = 0;
  unsigned beginCalls = 0, endCalls = 0;
  uint8_t address = 0;
  void (*receiver)(int) = nullptr;
  void begin(uint8_t value) { ++beginCalls; address = value; }
  void end() { ++endCalls; receiver = nullptr; }
  void onReceive(void (*callback)(int)) { receiver = callback; }
  int available() { return position < count; }
  int read() { return bytes[position++]; }
};
extern WireStub Wire;
