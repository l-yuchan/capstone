#pragma once
#include <stdint.h>
#ifdef __AVR__
#include <avr/pgmspace.h>
#else
#define PROGMEM
#endif

// Local civil time, midnight first, with a daily mean of about pH 6.000.
// Units: pH * 1000.
inline uint16_t targetPh(uint32_t seconds) {
  static const uint16_t values[24] PROGMEM = {
    5984,5980,5966,5958,5967,5975,5984,5992,6004,6019,6034,6058,
    6046,6022,5987,5999,5996,5996,6025,6005,6007,6000,6005,5990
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
