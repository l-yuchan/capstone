#include <assert.h>
#include "../src/pump_b.cpp"

uint32_t testNow = 0;
TestSerial Serial;
TestWire Wire;

void send(uint16_t high, uint16_t low, uint16_t main, uint16_t ph,
          uint8_t valid = 15) {
  static uint16_t seq = 0;
  uint8_t packet[FRAME_SIZE] = {0xa5, 1};
  put16(packet + 2, ++seq);
  packet[4] = valid;
  put16(packet + 5, ph);
  put16(packet + 7, high);
  put16(packet + 9, low);
  put16(packet + 11, main);
  packet[FRAME_SIZE - 1] = checksum(packet);
  memcpy(Wire.bytes, packet, FRAME_SIZE);
  Wire.count = FRAME_SIZE;
  Wire.position = 0;
  receiveFrame(FRAME_SIZE);
  testNow += 100;
  loop();
}

int main() {
  setup();
  // Startup without a complete baseline: pH alone can request a pair.
  Serial.command = 'a';
  send(0, 0, 45, 670, 12);
  assert(armed && activeMask == 3);
  send(0, 0, 0, 670, 8);
  assert(armed && activeMask == 3); // All sonars unavailable: same pH policy.
  send(0, 0, 45, 700, 12);
  assert(armed && activeMask == 0 && mixing);
  testNow += Config::MIX_MS;
  send(0, 0, 45, 700, 12);
  assert(activeMask == 0 && !mixing);

  send(70, 70, 45, 700);
  assert(levels.mode() == LevelMode::Measured);
  // One failure uses conservation and normal single-direction correction.
  send(60, 60, 0, 700, 11); // Estimated main distance = 65, band edge.
  assert(levels.mode() == LevelMode::Estimated && activeMask == 0);
  send(59, 60, 0, 700, 11); // Estimated main = 66, fill main.
  assert(activeMask == 1);
  // Losing a second sensor stops level correction when pH is normal.
  send(0, 60, 0, 700, 10);
  assert(armed && activeMask == 0 && levelCorrection == 0);
  send(0, 60, 0, 730, 10);
  assert(activeMask == 12); // Low tank pH pair, no one-way correction.
  send(0, 60, 0, 710, 10);
  assert(activeMask == 12); // Preserve target hysteresis.
  send(0, 60, 0, 700, 10);
  assert(activeMask == 0 && mixing);

  // Recovery restores level correction, including during mixing.
  send(59, 60, 66, 700);
  assert(levels.mode() == LevelMode::Measured && activeMask == 4);
  send(0, 0, 45, 700, 12);
  assert(activeMask == 0);
  // Remaining measured limits still apply in fallback mode.
  send(0, 0, 70, 670, 12);
  assert(!armed && activeMask == 0 && fault != nullptr);

  Serial.command = 'a';
  send(0, 0, 45, 670, 12);
  assert(armed && activeMask == 3);
  testNow += Config::STALE_MS;
  loop();
  assert(!armed && activeMask == 0);
  Serial.command = 'a';
  send(0, 0, 45, 670, 12);
  assert(armed && activeMask == 3);
  usedMs = Config::SESSION_PUMP_MS;
  send(0, 0, 45, 670, 12);
  assert(!armed && activeMask == 0);
  Serial.command = 'a';
  send(0, 0, 45, 670, 12);
  assert(armed && activeMask == 3);
  send(0, 0, 45, 670, 4); // pH failure still stops all outputs.
  assert(!armed && activeMask == 0);
  Serial.command = 'a';
  send(70, 70, 45, 700);
  assert(armed && activeMask == 0);
  send(50, 60, 0, 700, 11); // Estimated main = 75, outside safe limits.
  assert(!armed && activeMask == 0);
}
