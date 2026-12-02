#include <cassert>
#include <iostream>
#include "../../src/pump_b.cpp"
SerialStub Serial;
WireStub Wire;
EepromStub EEPROM;
std::string command(const std::string &input) {
  Serial.output.clear();
  for (char c : input) Serial.input.push_back(c);
  while (Serial.available()) loop();
  return Serial.output;
}
int main() {
  setup(); loop();
  assert(!localClock.valid() && !armed && !activeMask);
  command("a"); assert(!localClock.valid() && !armed);
  for (const std::string ending : {"\n", "\r", "\r\n"}) {
    const auto output = command("t19:27:00" + ending);
    assert(!enteringTime && localClock.valid());
    assert(localClock.seconds() == 19 * 3600 + 27 * 60);
    assert(target == targetPh(localClock.seconds()));
    assert(output.find("CLOCK_RX input=\"t19:27:00\" chars=8 end=") != std::string::npos);
    assert(output.find("time=19:27:00] CLOCK time set; millis clock running") != std::string::npos);
    assert(output.find("CLOCK_RX", output.find("CLOCK_RX") + 1) == std::string::npos);
  }
  const uint32_t before = localClock.seconds();
  auto output = command("t25:00:00\n");
  assert(output.find("invalid time") != std::string::npos);
  assert(localClock.seconds() == before);
  output = command("t18:00:09\b0\n");
  assert(output.find("input=\"t18:00:00\"") != std::string::npos);
  assert(localClock.seconds() == 18 * 3600);
  output = command("t18:00:09\x7f" "0\n");
  assert(output.find("input=\"t18:00:00\"") != std::string::npos);
  output = command("t18:00:001\n");
  assert(output.find("overflow; next byte rejected") != std::string::npos);
  command("t18:"); Serial.output.clear(); fakeNow() += 5001; loop();
  assert(!enteringTime && localClock.seconds() == 18 * 3600 + 5);
  assert(Serial.output.find("input=\"t18:\" chars=3 end=timeout") != std::string::npos);
  command("x"); command("t23:59:59\n");
  assert(operatorStopped && !activeMask);
  fakeNow() += 1000; loop(); assert(localClock.seconds() == 0);
  setup(); loop();
  assert(!localClock.valid() && !armed && !activeMask && target == 0);
  command("a"); assert(!armed && !localClock.valid());
  std::cout << "PASS: serial time/logs, LF/CR/CRLF, invalid input, editing, timeout, stop, reset requires time\n";
}
