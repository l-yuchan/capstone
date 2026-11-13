#pragma once
#include <stdint.h>

inline bool validSonarMm(uint16_t mm) { return mm > 0 && mm < 200; }

enum class LevelMode : uint8_t { Measured, Estimated, Unavailable };

// Equal, constant tank areas. Total water must remain in the three tanks.
// The last fully measured frame supplies the conserved sum of distances.
class LevelEstimator {
 public:
  void update(const uint16_t measured[3], uint8_t validMask) {
    knownMask_ = 0;
    uint8_t failures = 0, missing = 0;
    uint16_t measuredSum = 0;
    for (uint8_t i = 0; i < 3; ++i) {
      mm_[i] = measured[i];
      if ((validMask & (1 << i)) && validSonarMm(measured[i])) {
        knownMask_ |= 1 << i;
        measuredSum += measured[i];
      } else {
        ++failures;
        missing = i;
      }
    }
    mode_ = LevelMode::Unavailable;
    if (failures == 0) {
      referenceSum_ = measuredSum;
      haveReference_ = true;
      mode_ = LevelMode::Measured;
    } else if (failures == 1 && haveReference_) {
      const int16_t estimate = int16_t(referenceSum_) - int16_t(measuredSum);
      if (estimate > 0 && estimate < 200) {
        mm_[missing] = uint16_t(estimate);
        knownMask_ |= 1 << missing;
        mode_ = LevelMode::Estimated;
      }
    }
  }

  LevelMode mode() const { return mode_; }
  bool known(uint8_t tank) const { return knownMask_ & (1 << tank); }
  uint16_t mm(uint8_t tank) const { return mm_[tank]; }

 private:
  uint16_t mm_[3] = {};
  uint16_t referenceSum_ = 0;
  uint8_t knownMask_ = 0;
  bool haveReference_ = false;
  LevelMode mode_ = LevelMode::Unavailable;
};
