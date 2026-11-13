#pragma once
#include <stdint.h>
struct WireStub {
  uint8_t bytes[32] = {};
  uint8_t count = 0, position = 0;
  void begin(uint8_t) {}
  void onReceive(void (*)(int)) {}
  int available() { return position < count; }
  int read() { return bytes[position++]; }
};
extern WireStub Wire;
