#include <cassert>
#include <iostream>
#include "../../src/pump_b.cpp"
SerialStub Serial;
WireStub Wire;
EepromStub EEPROM;
std::string report() { Serial.output.clear(); status(); return Serial.output; }
void receive(uint16_t seq, bool corrupt = false) {
  uint8_t data[FRAME_SIZE] = {0xa5, 1};
  put16(data + 2, seq); data[4] = ALL_VALID;
  put16(data + 5, 812);
  put16(data + 7, 70); put16(data + 9, 70); put16(data + 11, 45);
  data[13] = checksum(data) ^ (corrupt ? 1 : 0);
  memcpy(Wire.bytes, data, FRAME_SIZE);
  Wire.count = FRAME_SIZE; Wire.position = 0;
  receiveFrame(FRAME_SIZE);
  loop();
}
int main() {
  setup();
  assert(report().find("rx_seq=none sensor=none sensor_age_ms=unknown") != std::string::npos);
  // Zero is a valid first sequence; neither seq=1 nor contiguous numbering is required.
  receive(0);
  assert(report().find("rx_seq=0 sensor=fresh sensor_age_ms=0") != std::string::npos);
  fakeNow() += 1000; receive(127);
  assert(report().find("rx_seq=127 sensor=fresh sensor_age_ms=0") != std::string::npos);
  fakeNow() += 1000; receive(127);
  assert(report().find("rx_seq=127 sensor=fresh sensor_age_ms=1000") != std::string::npos);
  fakeNow() += 1500; loop();
  assert(report().find("rx_seq=127 sensor=stale sensor_age_ms=2500") != std::string::npos);
  fakeNow() += 1000; receive(128, true);
  assert(report().find("rx_seq=127 sensor=invalid sensor_age_ms=3500") != std::string::npos);
  receive(129);
  assert(report().find("rx_seq=129 sensor=fresh sensor_age_ms=0") != std::string::npos);
  receive(65535); receive(0);
  assert(report().find("rx_seq=0 sensor=fresh sensor_age_ms=0") != std::string::npos);
  std::cout << "PASS: RX sequence/status logs, no data, duplicate, stale, rejected frame, recovery, sequence wrap\n";
}
