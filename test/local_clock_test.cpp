#include <cassert>
#include <iostream>
#include "local_clock.h"
#include "ph_schedule.h"

int main() {
  LocalClock clock;
  clock.update(123456);
  assert(!clock.valid());
  assert(!clock.set(24, 0, 0, 0));
  assert(!clock.set(0, 60, 0, 0));
  assert(!clock.set(0, 0, 60, 0));
  assert(!clock.valid());
  assert(clock.set(23, 59, 59, 100));
  clock.update(1099); assert(clock.seconds() == 86399);
  clock.update(1100); assert(clock.seconds() == 0);
  assert(targetPh(clock.seconds()) == 5984);
  // Preserve subsecond elapsed time over irregular updates.
  assert(clock.set(18, 0, 0, 0));
  for (uint32_t now = 1; now <= 3600000; ++now) clock.update(now);
  assert(clock.seconds() == 19 * 3600);
  assert(targetPh(clock.seconds()) == 6005);
  const uint32_t beforeInvalid = clock.seconds();
  assert(!clock.set(25, 0, 0, 3600001));
  assert(clock.valid() && clock.seconds() == beforeInvalid);
  // Run 100 days through two millis wraps, including fractional seconds.
  uint32_t now = UINT32_MAX - 500;
  assert(clock.set(23, 59, 59, now));
  uint64_t elapsed = 0;
  for (unsigned i = 0; i < 144000; ++i) {
    now += 60001; elapsed += 60001;
    clock.update(now);
    assert(clock.seconds() == (86399 + elapsed / 1000) % 86400);
  }
  clock.reset();
  assert(!clock.valid() && clock.seconds() == 0);
  clock.update(now + 60000); assert(!clock.valid());
  std::cout << "PASS: clock input validation, midnight, subsecond precision, 100 days, two millis wraps, reset\n";
}
