#pragma once
#include <stdint.h>
#include <cstring>
#include <string>
#include <deque>
struct __FlashStringHelper {};
#define F(s) (reinterpret_cast<const __FlashStringHelper *>(s))
#define HIGH 1
#define LOW 0
#define A0 14
#define A1 15
#define OUTPUT 1
#define INPUT_PULLUP 2
inline uint32_t &fakeNow() { static uint32_t n = 0; return n; }
inline uint32_t millis() { return fakeNow(); }
inline uint8_t *pinOutputs() { static uint8_t pins[32] = {}; return pins; }
inline void digitalWrite(uint8_t pin, uint8_t value) { pinOutputs()[pin] = value; }
inline std::deque<int> &rtcBits() { static std::deque<int> bits; return bits; }
inline bool &clockStuck() { static bool stuck = false; return stuck; }
inline uint32_t micros() { static uint32_t n = 0; return n++; }
inline void delayMicroseconds(int) {}
inline int digitalRead(uint8_t pin) {
  if (pin == A1) return !clockStuck();
  if (rtcBits().empty()) return 1;
  int bit = rtcBits().front(); rtcBits().pop_front(); return bit;
}
inline void pinMode(uint8_t, uint8_t) {}
inline void noInterrupts() {}
inline void interrupts() {}
struct SerialStub {
  std::deque<char> input;
  std::string output;
  void begin(int) {}
  int available() { return input.size(); }
  char read() { char c = input.front(); input.pop_front(); return c; }
  void print(const __FlashStringHelper *s) { output += reinterpret_cast<const char *>(s); }
  void print(char c) { output += c; }
  template<class T> void print(T n) { output += std::to_string(n); }
  template<class T> void println(T n) { print(n); output += '\n'; }
  void println() { output += '\n'; }
};
extern SerialStub Serial;
