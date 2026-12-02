#pragma once
#include <stdint.h>

// Daily local time seeded by the operator after each boot. No RTC required.
// Call update at least once per millis() cycle (49.7 days); the control loop
// calls it continuously. Keep subsecond remainder to avoid rounding drift.
class LocalClock {
 public:
  bool valid() const { return valid_; }
  uint32_t seconds() const { return seconds_; }
  void reset() { valid_ = false; seconds_ = 0; remainderMs_ = 0; }
  bool set(uint8_t hour, uint8_t minute, uint8_t second, uint32_t now) {
    if (hour > 23 || minute > 59 || second > 59) return false;
    seconds_ = uint32_t(hour) * 3600 + uint16_t(minute) * 60 + second;
    lastMs_ = now;
    remainderMs_ = 0;
    valid_ = true;
    return true;
  }
  void update(uint32_t now) {
    if (!valid_) return;
    const uint32_t elapsed = now - lastMs_;
    lastMs_ = now;
    remainderMs_ += elapsed % 1000;
    seconds_ = (seconds_ + elapsed / 1000 + remainderMs_ / 1000) % 86400UL;
    remainderMs_ %= 1000;
  }
 private:
  bool valid_ = false;
  uint16_t remainderMs_ = 0;
  uint32_t seconds_ = 0, lastMs_ = 0;
};
