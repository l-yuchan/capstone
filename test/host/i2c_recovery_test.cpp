#include <cassert>
#include <iostream>
#include "../../src/pump_b.cpp"
SerialStub Serial;
WireStub Wire;
EepromStub EEPROM;

void receive(uint16_t seq) {
  uint8_t data[FRAME_SIZE] = {0xa5, 1};
  put16(data + 2, seq); data[4] = ALL_VALID;
  put16(data + 5, 812);
  put16(data + 7, 70); put16(data + 9, 70); put16(data + 11, 45);
  data[13] = checksum(data);
  memcpy(Wire.bytes, data, FRAME_SIZE);
  Wire.count = FRAME_SIZE; Wire.position = 0;
  assert(Wire.receiver);
  Wire.receiver(FRAME_SIZE);
  loop();
}
int main() {
  setup();
  fakeNow() = Config::STALE_MS - 1; loop();
  assert(Wire.endCalls == 0);
  fakeNow() += 1; loop(); // Recover even without a first frame.
  assert(Wire.endCalls == 1 && Wire.beginCalls == 2);
  assert(Wire.address == Config::ADDRESS && Wire.receiver == receiveFrame);
  assert(!armed && activeMask == 0);
  for (unsigned i = 0; i < 100; ++i) loop();
  assert(Wire.endCalls == 1);
  fakeNow() += Config::STALE_MS; loop();
  assert(Wire.endCalls == 2);
  receive(42);
  assert(haveFrame && lastSequence == 42 && lastFresh == fakeNow());
  const uint32_t acceptedAt = lastFresh;
  fakeNow() += Config::STALE_MS - 1; loop();
  assert(Wire.endCalls == 2);
  armed = true; setPumps(3); usedMs = 1234; hourlyUsed = 5678;
  operatorStopped = true;
  fakeNow() += 1; loop();
  assert(Wire.endCalls == 3 && !armed && activeMask == 0);
  for (uint8_t pin : PUMP_PINS) assert(pinOutputs()[pin] == PUMP_OFF);
  assert(operatorStopped && usedMs == 1235 && hourlyUsed == 5679);
  assert(lastSequence == 42 && lastFresh == acceptedAt);
  receive(42); // A replay after recovery must not refresh the stream.
  assert(lastFresh == acceptedAt);
  fakeNow() += Config::STALE_MS; loop();
  assert(Wire.endCalls == 4);
  receive(43);
  assert(lastSequence == 43 && lastFresh == fakeNow());
  fakeNow() += 1000; receive(44);
  assert(Wire.endCalls == 4 && operatorStopped && !activeMask);
  // Retry subtraction remains valid across millis() wrap.
  fakeNow() = 0xfffffff0UL;
  lastFresh = fakeNow(); lastI2cRecovery = fakeNow();
  fakeNow() += Config::STALE_MS - 1; loop();
  assert(Wire.endCalls == 4);
  fakeNow() += 1; loop();
  assert(Wire.endCalls == 5);
  assert(Serial.output.find("slave receiver reinitialized") != std::string::npos);
  std::cout << "PASS: I2C startup/stale recovery, retry pacing, callback, stop/budgets, replay, millis wrap\n";
}
