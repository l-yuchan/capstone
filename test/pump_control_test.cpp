#include <cassert>
#include <iostream>
#include "../src/pump_b.cpp"

SerialStub Serial;
WireStub Wire;
EepromStub EEPROM;

void send(uint16_t high, uint16_t low, uint16_t main, uint16_t ph,
          uint8_t valid = 15, uint32_t elapsed = 100) {
  static uint16_t seq = 0;
  fakeNow() += elapsed;
  uint8_t packet[FRAME_SIZE] = {0xa5, 1};
  put16(packet + 2, ++seq);
  packet[4] = valid;
  put16(packet + 5, ph);
  put16(packet + 7, high);
  put16(packet + 9, low);
  put16(packet + 11, main);
  packet[FRAME_SIZE - 1] = checksum(packet);
  memcpy(Wire.bytes, packet, FRAME_SIZE);
  Wire.count = FRAME_SIZE; Wire.position = 0;
  receiveFrame(FRAME_SIZE);
  loop();
  for (uint8_t i = 0; i < 4; ++i)
    assert(pinOutputs()[PUMP_PINS[i]] == ((activeMask & (1 << i)) ? LOW : HIGH));
  Serial.output.clear();
}
void recover() {
  for (unsigned i = 0; i < 35; ++i) send(70, 70, 45, 602, 15, 1000);
  assert(armed);
}
int main() {
  static_assert(PUMP_ON == LOW && PUMP_OFF == HIGH, "Preserve active-low hardware");
  setup();
  for (char c : std::string("t18:00:00\n")) Serial.input.push_back(c);
  loop();
  assert(localClock.valid());
  for (uint8_t pin : PUMP_PINS) assert(pinOutputs()[pin] == HIGH);
  // No complete baseline: pH alone can request a pair after automatic arming.
  for (unsigned i = 0; i < 35; ++i) send(0, 0, 45, 580, 12, 1000);
  assert(armed && activeMask == 3);
  send(0, 0, 0, 580, 8);
  assert(armed && activeMask == 3);
  send(0, 0, 45, 603, 12);
  assert(armed && !activeMask && mixing);
  for (unsigned i = 0; i < 31; ++i) send(0, 0, 45, 602, 12, 1000);
  assert(!activeMask && !mixing);

  send(70, 70, 45, 602);
  assert(levels.mode() == LevelMode::Measured);
  send(60, 60, 0, 602, 11); // main estimate 65: band edge
  assert(levels.mode() == LevelMode::Estimated && !activeMask);
  send(59, 60, 0, 602, 11); // main estimate 66: fill
  assert(activeMask == 1);
  send(0, 60, 0, 602, 10);
  assert(armed && !activeMask && !levelCorrection);
  send(0, 60, 0, 630, 10);
  assert(activeMask == 12);
  send(0, 60, 0, 610, 10);
  assert(activeMask == 12); // keep exchange until interpolated target crossed
  send(0, 60, 0, 602, 10);
  assert(!activeMask && mixing);
  send(59, 60, 66, 602);
  assert(levels.mode() == LevelMode::Measured && activeMask == 4);
  send(0, 0, 45, 602, 12);
  assert(!activeMask);
  send(0, 0, 70, 580, 12);
  assert(!armed && !activeMask && fault);

  recover();
  send(0, 0, 45, 580, 12); assert(activeMask == 3);
  fakeNow() += Config::STALE_MS; loop();
  assert(!armed && !activeMask);
  recover();
  send(0, 0, 45, 580, 12); assert(activeMask == 3);
  usedMs = Config::BURST_PUMP_MS;
  send(0, 0, 45, 580, 12); assert(!armed && !activeMask);
  recover();
  send(0, 0, 45, 580, 4); // pH failure still rejects transport
  assert(!armed && !activeMask);
  recover();
  send(50, 60, 0, 602, 11); // main estimate 75: unsafe
  assert(!armed && !activeMask);
  std::cout << "PASS: active-low GPIO, partial sonar, level inference, paired fallback, recovery\n";
}
