#pragma once

#include <stdint.h>

namespace car2 {

class ObstacleGuard {
 public:
  static constexpr uint16_t STOP_MM = 200;
  uint16_t distanceMm = 0;
  bool valid = false;

  void updateEcho(uint32_t echoMicros) {
    // Only a valid measured distance changes the obstacle latch.
    // Missing/out-of-range echoes neither trigger a stop nor release one.
    valid = echoMicros > 0 && echoMicros <= 23200;
    if (!valid) {
      distanceMm = 0;
      return;
    }
    distanceMm = (echoMicros * 10UL + 29) / 58;
    frontBlocked = distanceMm <= STOP_MM;
  }

  bool blocked() const { return frontBlocked; }

 private:
  bool frontBlocked = false;
};

}  // namespace car2
