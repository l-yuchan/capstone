#include <assert.h>
#include "level_estimator.h"
#include "telemetry.h"

int main() {
  assert(!validSonarMm(0));
  assert(validSonarMm(1));
  assert(validSonarMm(199));
  assert(!validSonarMm(200));
  assert(!validSonarMm(1200));

  LevelEstimator levels;
  uint16_t distances[] = {60, 60, 45};
  levels.update(distances, 6);
  assert(levels.mode() == LevelMode::Unavailable); // No baseline yet.
  assert(!levels.known(0) && levels.known(1) && levels.known(2));
  levels.update(distances, 7);
  assert(levels.mode() == LevelMode::Measured);

  // A transfer increases one distance and decreases another equally.
  for (uint8_t failed = 0; failed < 3; ++failed) {
    uint16_t transferred[] = {70, 55, 40};
    const uint16_t expected = transferred[failed];
    transferred[failed] = 1200;
    levels.update(transferred, 7); // Also reject bad numeric values with bit set.
    assert(levels.mode() == LevelMode::Estimated);
    assert(levels.mm(failed) == expected);
    assert(levels.known(failed));
  }
  uint16_t failed[] = {0, 200, 45};
  levels.update(failed, 4);
  assert(levels.mode() == LevelMode::Unavailable);
  assert(!levels.known(0) && !levels.known(1) && levels.known(2));
  levels.update(failed, 0);
  assert(!levels.known(2)); // Never reuse a stale known flag.

  uint16_t impossible[] = {0, 100, 100};
  levels.update(impossible, 6);
  assert(levels.mode() == LevelMode::Unavailable); // Negative estimate.
  uint16_t zeroEstimate[] = {0, 80, 85};
  levels.update(zeroEstimate, 6);
  assert(levels.mode() == LevelMode::Unavailable);
  uint16_t newBaseline[] = {100, 100, 100};
  levels.update(newBaseline, 7);
  uint16_t tooLarge[] = {0, 50, 50};
  levels.update(tooLarge, 6);
  assert(levels.mode() == LevelMode::Unavailable); // Estimate exactly 200.
  levels.update(distances, 7);
  assert(levels.mode() == LevelMode::Measured); // Recovery refreshes baseline.
  uint16_t recovered[] = {0, 55, 40};
  levels.update(recovered, 6);
  assert(levels.mm(0) == 70);

  uint8_t frame[FRAME_SIZE] = {0xa5, 1};
  put16(frame + 5, 700);
  for (uint8_t mask = 0; mask < 8; ++mask) {
    frame[4] = mask | 8;
    frame[FRAME_SIZE - 1] = checksum(frame);
    assert(validFrame(frame)); // Every sonar failure combination is accepted.
  }
  frame[4] = 7;
  frame[FRAME_SIZE - 1] = checksum(frame);
  assert(!validFrame(frame)); // pH failure still rejects the frame.
  frame[4] = 0x18;
  frame[FRAME_SIZE - 1] = checksum(frame);
  assert(!validFrame(frame)); // Reserved bits.
  frame[4] = 8;
  put16(frame + 5, 1401);
  frame[FRAME_SIZE - 1] = checksum(frame);
  assert(!validFrame(frame));
  put16(frame + 5, 700);
  frame[FRAME_SIZE - 1] = checksum(frame) ^ 1;
  assert(!validFrame(frame));
}
