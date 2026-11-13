#pragma once
#include <stdint.h>
struct LocalRtc {
  bool valid = true;
  uint32_t value = 0;
  bool adjust(uint8_t h, uint8_t m, uint8_t s) { return h < 24 && m < 60 && s < 60; }
  void begin() {}
  bool seconds(uint32_t &s) { s = value; return valid; }
};
