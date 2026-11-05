#pragma once
#include <stdint.h>

// Explicit little-endian wire format: magic, version, sequence(2),
// valid mask, pH*100(2), high/low/main distance mm(6), XOR checksum.
constexpr uint8_t FRAME_SIZE = 14;
constexpr uint8_t ALL_VALID = 0x0f;

inline void put16(uint8_t *p, uint16_t v) {
  p[0] = v & 0xff;
  p[1] = v >> 8;
}
inline uint16_t get16(const uint8_t *p) {
  return uint16_t(p[0]) | (uint16_t(p[1]) << 8);
}
inline uint8_t checksum(const uint8_t *p) {
  uint8_t result = 0;
  for (uint8_t i = 0; i < FRAME_SIZE - 1; ++i) result ^= p[i];
  return result;
}
inline bool validFrame(const uint8_t *p) {
  return p[0] == 0xa5 && p[1] == 1 && p[4] == ALL_VALID &&
         get16(p + 5) <= 1400 && checksum(p) == p[FRAME_SIZE - 1];
}
