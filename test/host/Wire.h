#pragma once
#include <stdint.h>
struct WireStub {
  void begin(uint8_t) {}
  void onReceive(void (*)(int)) {}
  int available() { return 0; }
  int read() { return 0; }
};
extern WireStub Wire;
