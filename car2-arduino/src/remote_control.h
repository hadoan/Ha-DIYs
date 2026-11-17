#pragma once

#include <stdint.h>

namespace car2 {

enum class Motion : uint8_t { Stopped, Forward, Backward, Left, Right };

class RemoteControl {
 public:
  static constexpr uint32_t HOLD_TIMEOUT_MS = 350;
  Motion motion = Motion::Stopped;
  uint8_t speed = 100;

  void stop() { motion = Motion::Stopped; }

  bool setFrontBlocked(bool blocked) {
    frontBlocked = blocked;
    if (blocked && motion != Motion::Stopped) {
      stop();
      return true;
    }
    return false;
  }

  bool tick(uint32_t now) {
    if (motion != Motion::Stopped && uint32_t(now - lastMotionAt) >= HOLD_TIMEOUT_MS) {
      stop();
      return true;
    }
    return false;
  }

  bool handle(uint16_t address, uint16_t command, bool repeat, uint32_t now) {
    tick(now);
    if (address != 0x00) return false;
    switch (command) {
      case 0x1C:  // 5
      case 0x47:  // FUNC/STOP
      case 0x45:  // POWER
      case 0x40:  // PLAY/PAUSE
      case 0x16:  // 0
        stop();
        return true;
      case 0x46:  // VOL+
      case 0x15:  // VOL-
        if (repeat) return false;
        if (command == 0x46) speed = speed > 230 ? 255 : speed + 25;
        else speed = speed < 75 ? 50 : speed - 25;
        return true;
    }

    Motion requested;
    switch (command) {
      case 0x18: case 0x09: requested = Motion::Forward; break;   // 2 / up
      case 0x52: case 0x07: requested = Motion::Backward; break;  // 8 / down
      case 0x08: case 0x44: requested = Motion::Left; break;      // 4 / <<
      case 0x5A: case 0x43: requested = Motion::Right; break;     // 6 / >>
      default: return false;
    }
    if (frontBlocked) {
      stop();
      return false;
    }
    // A repeat can maintain a held direction, but cannot start or resume it.
    if (repeat && (motion == Motion::Stopped || command != lastMotionCommand)) return false;
    motion = requested;
    lastMotionCommand = command;
    lastMotionAt = now;
    return true;
  }

  int16_t leftPower() const {
    switch (motion) {
      case Motion::Forward: case Motion::Right: return speed;
      case Motion::Backward: return -int16_t(speed);
      default: return 0;
    }
  }

  int16_t rightPower() const {
    switch (motion) {
      case Motion::Forward: case Motion::Left: return speed;
      case Motion::Backward: return -int16_t(speed);
      default: return 0;
    }
  }

 private:
  bool frontBlocked = true;
  uint32_t lastMotionAt = 0;
  uint16_t lastMotionCommand = 0;
};

}  // namespace car2
