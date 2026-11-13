#pragma once
#include <stdint.h>
#ifdef __AVR__
#include <avr/pgmspace.h>
#else
#define PROGMEM
#endif

// Local civil time, midnight first. Units: pH * 1000.
inline uint16_t targetPh(uint32_t seconds) {
  static const uint16_t values[24] PROGMEM = {
    8084,8080,8066,8058,8067,8075,8084,8092,8104,8119,8134,8158,
    8146,8122,8087,8099,8096,8096,8125,8105,8107,8100,8105,8090
  };
  seconds %= 86400UL;
  const uint8_t hour = seconds / 3600;
#ifdef __AVR__
  const int32_t a = pgm_read_word(values + hour);
  const int32_t b = pgm_read_word(values + (hour + 1) % 24);
#else
  const int32_t a = values[hour], b = values[(hour + 1) % 24];
#endif
  const int32_t delta = (b - a) * int32_t(seconds % 3600);
  return a + (delta >= 0 ? delta + 1800 : delta - 1800) / 3600;
}
