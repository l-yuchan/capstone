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
  const uint32_t expectedTime = (18 * 3600UL + simulatedMs / 1000) % 86400UL;
  if (send) {
    uint8_t data[FRAME_SIZE] = {0xa5, 1};
    put16(data + 2, ++seq); data[4] = ALL_VALID;
    put16(data + 5, ph ? ph : (targetPh(expectedTime) + 5) / 10);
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
void setSimTime() {
  const uint32_t seconds = (18 * 3600UL + simulatedMs / 1000) % 86400UL;
  char command[12];
  snprintf(command, sizeof(command), "t%02u:%02u:%02u\n", unsigned(seconds / 3600),
           unsigned(seconds / 60 % 60), unsigned(seconds % 60));
  for (char c : std::string(command)) Serial.input.push_back(c);
  loop();
  assert(localClock.valid());
}
int main() {
  const uint16_t expected[24] = {5984,5980,5966,5958,5967,5975,5984,5992,6004,6019,6034,6058,6046,6022,5987,5999,5996,5996,6025,6005,6007,6000,6005,5990};
  for (unsigned h = 0; h < 24; ++h) {
    assert(targetPh(h * 3600) == expected[h]);
    const int midpoint = targetPh(h * 3600 + 1800);
    assert(abs(2 * midpoint - expected[h] - expected[(h + 1) % 24]) <= 1);
  }
  assert(targetPh(86400) == 5984);
  setup();
  // Startup gating, then two unattended days with a moving daily target.
  tick(); assert(!armed && activeMask == 0);
  waitSeconds(12); assert(!armed && !localClock.valid());
  setSimTime();
  waitSeconds(32); assert(armed);
  for (unsigned i = 0; i < 48 * 3600; ++i) {
    tick(); assert(armed && activeMask == 0);
    assert(abs(int(target) - int(targetPh((18 * 3600UL + simulatedMs / 1000) % 86400UL))) <= 1);
  }
  // Stale stream and bad data shut outputs off and recover autonomously.
  tick(1000, true, 580); assert(activeMask == 3);
  tick(3000, false); assert(!armed && activeMask == 0);
  waitSeconds(32); assert(armed);
  badPacket = true; tick(); assert(!armed && activeMask == 0);
  waitSeconds(32); assert(armed);
  // Unsafe water is never pumped back from outside the safe envelope.
  tick(1000, true, 580, 20); assert(!armed && !activeMask);
  waitSeconds(32); assert(armed);
  // Level recovery falls back to the other reservoir.
  tick(1000, true, 600, 66, 95, 70); assert(activeMask == 4);
  tick(); assert(!activeMask);
  // x survives reboot through EEPROM; a only restores automatic eligibility.
  Serial.input.push_back('x'); tick(); assert(!armed && EEPROM.value == 0x53);
  operatorStopped = false; setup(); assert(operatorStopped);
  assert(!localClock.valid() && target == 0);
  setSimTime();
  waitSeconds(40); assert(!armed);
  Serial.input.push_back('a'); tick(); waitSeconds(32); assert(armed);
  // Time input stays nonblocking; malformed input cannot change the running clock.
  for (char c : std::string("t25:99:00\n")) Serial.input.push_back(c);
  tick(); assert(!armed && !activeMask && !enteringTime);
  waitSeconds(35); assert(armed);
  Serial.input.push_back('t'); tick(); assert(enteringTime && !activeMask);
  waitSeconds(6); assert(!enteringTime);
  waitSeconds(35); assert(armed);
  // Same sequence replay must not refresh freshness.
  tick(1000, true, 580); assert(activeMask == 3);
  for (unsigned i = 0; i < 3; ++i) { --seq; tick(); }
  assert(!armed && !activeMask);
  waitSeconds(35); assert(armed);
  // No safe level path waits rather than forcing a pump on.
  tick(1000, true, 600, 66, 95, 95); assert(!armed && !activeMask);
  waitSeconds(35); assert(armed);
  // Burst rest does not erase rolling usage; hour limit eventually blocks retries.
  bool burstSeen = false, hourSeen = false;
  for (unsigned i = 0; i < 1800; ++i) {
    tick(1000, true, 580);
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
  lastFresh = fakeNow(); lastLog = fakeNow();
  const uint32_t secondsBeforeWrap = localClock.seconds();
  // Rebase the test clock without advancing other controller timeouts by 49 days.
  assert(localClock.set(secondsBeforeWrap / 3600, secondsBeforeWrap / 60 % 60,
                        secondsBeforeWrap % 60, fakeNow()));
  for (unsigned i = 0; i < 40; ++i) { tick(); assert(armed && !activeMask); }
  assert(localClock.seconds() == (secondsBeforeWrap + 40) % 86400UL);
  std::cout << "PASS: schedule, 48h, stale/corrupt frames, levels, boot clock input, stop/resume, budgets, millis wrap\n";
}
