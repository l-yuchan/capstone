#pragma once
#include <stdint.h>
struct TestWire {
  uint8_t bytes[32] = {};
  uint8_t count = 0, position = 0;
  void begin(uint8_t) {}
  void onReceive(void (*)(int)) {}
  bool available() { return position < count; }
  uint8_t read() { return bytes[position++]; }
};
extern TestWire Wire;
