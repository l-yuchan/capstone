#include <cassert>
#include <iostream>
#include "../../include/local_rtc.h"
void transaction(std::initializer_list<uint8_t> data) {
  // START bus free, address ACK, register ACK, repeated START, read-address ACK.
  for (int bit : {1, 0, 0, 1, 0}) rtcBits().push_back(bit);
  for (uint8_t value : data)
    for (int i = 7; i >= 0; --i) rtcBits().push_back((value >> i) & 1);
}
bool readTime(uint8_t status, uint8_t s, uint8_t m, uint8_t h, uint32_t &seconds) {
  rtcBits().clear(); rtcBits().push_back(1); // recovery: bus already free
  transaction({status});
  if (!(status & 0x80)) transaction({s, m, h});
  LocalRtc rtc;
  rtc.begin();
  const bool result = rtc.seconds(seconds);
  assert(rtcBits().empty());
  return result;
}
int main() {
  uint32_t seconds;
  assert(readTime(0, 0x59, 0x59, 0x23, seconds) && seconds == 86399);
  assert(readTime(0, 0, 0, 0, seconds) && seconds == 0);
  assert(readTime(0, 0, 0, 0x52, seconds) && seconds == 0); // 12AM
  assert(readTime(0, 0, 0, 0x72, seconds) && seconds == 43200); // 12PM
  assert(readTime(0, 0x30, 0x15, 0x61, seconds) && seconds == 47730); // 1:15:30PM
  assert(!readTime(0x80, 0, 0, 0, seconds)); // oscillator stopped
  assert(!readTime(0, 0x6a, 0, 0, seconds)); // corrupt BCD
  assert(!readTime(0, 0, 0x60, 0, seconds));
  assert(!readTime(0, 0, 0, 0x24, seconds));
  assert(!readTime(0, 0, 0, 0x40, seconds)); // 12h mode with hour 0
  LocalRtc rtc;
  rtcBits().clear();
  assert(!rtc.seconds(seconds)); // absent device/NACK
  clockStuck() = true;
  assert(!rtc.seconds(seconds)); // bounded clock-stretch timeout
  clockStuck() = false;
  assert(!rtc.adjust(24, 0, 0));
  assert(!rtc.adjust(0, 60, 0));
  std::cout << "PASS: RTC 24/12h decode, midnight/noon, OSF, invalid BCD, NACK, stuck SCL\n";
}
