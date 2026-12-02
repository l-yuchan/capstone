#define CAPSTONE_PH_ONLY 1
#include <cassert>
#include <iostream>
#include "../../src/pump_b.cpp"

SerialStub Serial;
WireStub Wire;
EepromStub EEPROM;

void sendPh(uint16_t ph, uint8_t valid = ALL_VALID) {
  static uint16_t sequence = 0;
  fakeNow() += 1000;
  uint8_t packet[FRAME_SIZE] = {0xa5, 1};
  put16(packet + 2, ++sequence);
  packet[4] = valid;
  put16(packet + 5, ph);
  put16(packet + 7, 100);
  put16(packet + 9, 40);
  put16(packet + 11, 70);
  packet[FRAME_SIZE - 1] = checksum(packet);
  memcpy(Wire.bytes, packet, FRAME_SIZE);
  Wire.count = FRAME_SIZE;
  Wire.position = 0;
  receiveFrame(FRAME_SIZE);
  loop();
  Serial.output.clear();
}

int main() {
  setup();
  for (const char c : std::string("t18:00:00\n")) Serial.input.push_back(c);
  loop();
  for (unsigned i = 0; i < 35; ++i) sendPh(602);
  assert(armed && activeMask == 0);
  for (uint8_t i = 0; i < 3; ++i) assert(!levels.known(i));

  sendPh(580);
  assert(activeMask == 3);
  sendPh(603);
  assert(activeMask == 0 && mixing);
  for (unsigned i = 0; i < 31; ++i) sendPh(630, 0x08);
  assert(activeMask == 12);

  sendPh(630, 0x07);
  assert(!armed && activeMask == 0);
  for (unsigned i = 0; i < 35; ++i) sendPh(630, 0x08);
  assert(armed && activeMask == 12);
  fakeNow() += Config::STALE_MS;
  loop();
  assert(!armed && activeMask == 0);
  std::cout << "PASS: pH-only paired exchange ignores level data and stops on invalid or stale pH\n";
}
