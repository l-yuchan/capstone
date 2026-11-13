#include <cassert>
#include <iostream>
#include "../../src/pump_b.cpp"
SerialStub Serial;
WireStub Wire;
EepromStub EEPROM;
uint64_t simulatedMs = 0;
uint16_t seq = 0;
void tick(uint32_t advance = 1000, bool send = true, uint16_t ph = 0,
          uint16_t main = 45, uint16_t high = 70, uint16_t low = 70) {
  simulatedMs += advance;
  fakeNow() += advance;
  rtc.value = (18 * 3600UL + simulatedMs / 1000) % 86400UL;
  if (send) {
    uint8_t data[FRAME_SIZE] = {0xa5, 1};
    put16(data + 2, ++seq); data[4] = ALL_VALID;
    put16(data + 5, ph ? ph : (targetPh(rtc.value) + 5) / 10);
    put16(data + 7, high); put16(data + 9, low); put16(data + 11, main);
    data[13] = checksum(data);
    assert(validFrame(data));
    for (uint8_t i = 0; i < FRAME_SIZE; ++i) inbox[i] = data[i];
    pending = true;
  }
  loop();
  Serial.output.clear();
}
void waitSeconds(unsigned n, uint16_t ph = 0) { while (n--) tick(1000, true, ph); }
int main() {
  const uint16_t expected[24] = {8084,8080,8066,8058,8067,8075,8084,8092,8104,8119,8134,8158,8146,8122,8087,8099,8096,8096,8125,8105,8107,8100,8105,8090};
  for (unsigned h = 0; h < 24; ++h) {
    assert(targetPh(h * 3600) == expected[h]);
    const int midpoint = targetPh(h * 3600 + 1800);
    assert(abs(2 * midpoint - expected[h] - expected[(h + 1) % 24]) <= 1);
  }
  assert(targetPh(86400) == 8084);
  setup();
  // Startup gating, then two unattended days with a moving daily target.
  tick(); assert(!armed && activeMask == 0);
  waitSeconds(12); assert(armed);
  for (unsigned i = 0; i < 48 * 3600; ++i) {
    tick(); assert(armed && activeMask == 0);
    assert(abs(int(target) - int(targetPh(rtc.value))) <= 1);
  }
  // Stale stream and bad data shut outputs off and recover autonomously.
  tick(1000, true, 790); assert(activeMask == 3);
  tick(3000, false); assert(!armed && activeMask == 0);
  waitSeconds(32); assert(armed);
  badPacket = true; tick(); assert(!armed && activeMask == 0);
  waitSeconds(32); assert(armed);
  // Unsafe water is never pumped back from outside the safe envelope.
  tick(1000, true, 790, 20); assert(!armed && !activeMask);
  waitSeconds(32); assert(armed);
  // Level recovery falls back to the other reservoir.
  tick(1000, true, 810, 66, 95, 70); assert(activeMask == 4);
  tick(); assert(!activeMask);
  // RTC failure and a frozen clock inhibit operation, then recover.
  rtc.valid = false; waitSeconds(6); assert(!armed && !activeMask);
  rtc.valid = true; waitSeconds(35); assert(armed);
  rtc.value = clockSeconds;
  fakeNow() += 5000; loop(); assert(!clockValid && !armed);
  waitSeconds(35); assert(armed);
  // x survives reboot through EEPROM; a only restores automatic eligibility.
  Serial.input.push_back('x'); tick(); assert(!armed && EEPROM.value == 0x53);
  operatorStopped = false; setup(); assert(operatorStopped);
  waitSeconds(40); assert(!armed);
  Serial.input.push_back('a'); tick(); waitSeconds(32); assert(armed);
  // Time input stays nonblocking; malformed input cannot write RTC.
  for (char c : std::string("t25:99:00\n")) Serial.input.push_back(c);
  tick(); assert(!armed && !activeMask && !enteringTime);
  waitSeconds(35); assert(armed);
  Serial.input.push_back('t'); tick(); assert(enteringTime && !activeMask);
  waitSeconds(6); assert(!enteringTime);
  waitSeconds(35); assert(armed);
  // Same sequence replay must not refresh freshness.
  tick(1000, true, 790); assert(activeMask == 3);
  for (unsigned i = 0; i < 3; ++i) { --seq; tick(); }
  assert(!armed && !activeMask);
  waitSeconds(35); assert(armed);
  // No safe level path waits rather than forcing a pump on.
  tick(1000, true, 810, 66, 95, 95); assert(!armed && !activeMask);
  waitSeconds(35); assert(armed);
  // Burst rest does not erase rolling usage; hour limit eventually blocks retries.
  bool burstSeen = false, hourSeen = false;
  for (unsigned i = 0; i < 1800; ++i) {
    tick(1000, true, 790);
    if (!armed && usedMs >= Config::BURST_PUMP_MS) burstSeen = true;
    if (hourlyUsed >= Config::HOURLY_PUMP_MS) {
      hourSeen = true; assert(!armed && !activeMask);
    }
  }
  assert(burstSeen && hourSeen);
  waitSeconds(3700); assert(armed && hourlyUsed == 0);
  // Exercise subtraction-based timers across the 49.7-day millis wrap.
  fakeNow() = UINT32_MAX - 15000;
  lastTick = fakeNow(); minuteAt = fakeNow();
  lastFresh = fakeNow(); lastRtcPoll = fakeNow(); clockReadAt = fakeNow(); lastLog = fakeNow();
  for (unsigned i = 0; i < 40; ++i) { tick(); assert(armed && !activeMask); }
  std::cout << "PASS: schedule, 48h, stale/corrupt frames, levels, RTC, stop/resume, budgets, millis wrap\n";
}
