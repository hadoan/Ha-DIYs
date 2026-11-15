#include "../src/remote_control.h"
#include "../src/obstacle_guard.h"

#include <assert.h>
#include <initializer_list>
#include <stdio.h>

using car2::Motion;
using car2::RemoteControl;

RemoteControl openRoad() {
  RemoteControl remote;
  remote.setFrontBlocked(false);
  return remote;
}

int main() {
  RemoteControl boot;
  assert(boot.motion == Motion::Stopped);
  assert(boot.leftPower() == 0 && boot.rightPower() == 0);
  assert(!boot.handle(0, 0x18, true, 0));
  assert(!boot.handle(0, 0x18, false, 0)); // No drive before a range check.
  assert(!boot.handle(0, 0x52, false, 0));

  struct DirectionCase { uint16_t command; Motion motion; int16_t left; int16_t right; };
  const DirectionCase directions[] = {
      {0x18, Motion::Forward, 100, 100}, {0x09, Motion::Forward, 100, 100},
      {0x52, Motion::Backward, -100, -100}, {0x07, Motion::Backward, -100, -100},
      {0x08, Motion::Left, 0, 100}, {0x44, Motion::Left, 0, 100},
      {0x5A, Motion::Right, 100, 0}, {0x43, Motion::Right, 100, 0},
  };
  for (const auto &item : directions) {
    RemoteControl remote = openRoad();
    assert(remote.handle(0, item.command, false, 1000));
    assert(remote.motion == item.motion);
    assert(remote.leftPower() == item.left && remote.rightPower() == item.right);
    assert(!remote.tick(1349));
    assert(remote.tick(1350));
    assert(remote.leftPower() == 0 && remote.rightPower() == 0);
    assert(!remote.handle(0, item.command, true, 1351));
  }

  const uint16_t stopCommands[] = {0x1C, 0x47, 0x45, 0x40, 0x16};
  for (uint16_t command : stopCommands) {
    for (bool repeat : {false, true}) {
      RemoteControl remote = openRoad();
      remote.handle(0, 0x18, false, 0);
      assert(remote.handle(0, command, repeat, 100));
      assert(remote.motion == Motion::Stopped);
      assert(!remote.handle(0, 0x18, true, 200));
      assert(remote.handle(0, 0x18, false, 201));
    }
  }

  RemoteControl held = openRoad();
  held.handle(0, 0x18, false, 1000);
  for (uint32_t now = 1100; now <= 2000; now += 100) {
    assert(held.handle(0, 0x18, true, now));
    assert(held.motion == Motion::Forward);
  }
  assert(!held.handle(0, 0x52, true, 2100)); // A repeat cannot change direction.
  assert(!held.tick(2349));
  assert(held.tick(2350));
  assert(!held.handle(0, 0x18, true, 2400));
  assert(held.handle(0, 0x52, false, 2401));
  assert(held.motion == Motion::Backward);
  held.stop(); // Same controller entry point used by USB STOP.
  assert(!held.handle(0, 0x52, true, 2402));

  RemoteControl noise = openRoad();
  noise.handle(0, 0x18, false, 0);
  assert(!noise.handle(1, 0x18, false, 100));
  assert(!noise.handle(0, 0xFFFF, false, 200));
  assert(!noise.handle(0x100, 0x47, false, 250));
  assert(noise.tick(350)); // Wrong addresses/keys do not extend movement.

  RemoteControl speed = openRoad();
  assert(speed.handle(0, 0x46, false, 0));
  assert(speed.speed == 125 && speed.motion == Motion::Stopped);
  assert(!speed.handle(0, 0x46, true, 1));
  assert(speed.speed == 125);
  for (int i = 0; i < 20; ++i) speed.handle(0, 0x46, false, 2 + i);
  assert(speed.speed == 255);
  speed.handle(0, 0x18, false, 100);
  assert(speed.leftPower() == 255);
  speed.handle(0, 0x15, false, 150);
  assert(speed.leftPower() == 230);
  for (int i = 0; i < 20; ++i) speed.handle(0, 0x15, false, 151 + i);
  assert(speed.speed == 50 && speed.leftPower() == 50);
  assert(speed.tick(450)); // Speed changes do not extend the last direction.

  RemoteControl rollover = openRoad();
  rollover.handle(0, 0x18, false, UINT32_MAX - 100);
  assert(!rollover.tick(248));
  assert(rollover.tick(249));

  // One blocked sample immediately stops ALL directions, including reverse.
  for (uint16_t command : {0x18, 0x09, 0x52, 0x07, 0x08, 0x44, 0x5A, 0x43}) {
    RemoteControl remote = openRoad();
    assert(remote.handle(0, command, false, 0));
    assert(remote.setFrontBlocked(true));
    assert(remote.leftPower() == 0 && remote.rightPower() == 0);
    assert(!remote.handle(0, command, false, 10));
    assert(!remote.handle(0, command, true, 11));
    assert(remote.motion == Motion::Stopped);
    remote.setFrontBlocked(false);
    assert(remote.motion == Motion::Stopped);
    assert(!remote.handle(0, command, true, 20)); // Clearing must not restart.
    assert(remote.handle(0, command, false, 30));
  }
  RemoteControl retreat;
  assert(!retreat.handle(0, 0x52, false, 0));
  assert(!retreat.setFrontBlocked(true));
  assert(retreat.leftPower() == 0 && retreat.rightPower() == 0);
  assert(!retreat.handle(0, 0x18, false, 10));
  assert(retreat.motion == Motion::Stopped);
  assert(retreat.handle(0, 0x47, false, 11));

  car2::ObstacleGuard sonar;
  assert(!sonar.valid && !sonar.blocked());
  sonar.updateEcho(0); // No echo alone must not introduce an obstacle stop.
  assert(!sonar.valid && !sonar.blocked());
  sonar.updateEcho(2900); // 50 cm clears immediately, without two samples.
  assert(sonar.valid && sonar.distanceMm == 500 && !sonar.blocked());
  sonar.updateEcho(0);
  assert(!sonar.valid && !sonar.blocked());
  sonar.updateEcho(1160); // Exactly 20 cm stops on this first close reading.
  assert(sonar.valid && sonar.distanceMm == 200 && sonar.blocked());
  sonar.updateEcho(0); // A missing echo cannot release an existing stop.
  assert(!sonar.valid && sonar.blocked());
  sonar.updateEcho(24000); // Beyond specified 4 m range: preserve the latch.
  assert(!sonar.valid && sonar.blocked());
  sonar.updateEcho(1218); // 21 cm clears; no 25 cm hysteresis remains.
  assert(sonar.valid && sonar.distanceMm == 210 && !sonar.blocked());
  sonar.updateEcho(24000);
  assert(!sonar.valid && !sonar.blocked());
  sonar.updateEcho(23200);
  assert(sonar.valid && sonar.distanceMm == 4000 && !sonar.blocked());
  sonar.updateEcho(100); // Very close echoes also stop.
  assert(sonar.blocked());

  // Sensor -> controller: missing echoes must not interrupt a held command.
  RemoteControl car;
  sonar.updateEcho(0);
  car.setFrontBlocked(sonar.blocked());
  assert(!car.handle(0, 0x18, false, 1900)); // Previous close reading stays latched.
  sonar.updateEcho(1218);
  car.setFrontBlocked(sonar.blocked());
  assert(car.handle(0, 0x18, false, 2000));
  for (uint32_t now = 2065; now < 2300; now += 65) {
    sonar.updateEcho(0);
    assert(!car.setFrontBlocked(sonar.blocked()));
    assert(car.handle(0, 0x18, true, now));
    assert(car.leftPower() == 100 && car.rightPower() == 100);
  }
  sonar.updateEcho(1160);
  assert(car.setFrontBlocked(sonar.blocked()));
  assert(car.leftPower() == 0 && car.rightPower() == 0);
  sonar.updateEcho(0);
  car.setFrontBlocked(sonar.blocked());
  assert(!car.handle(0, 0x18, false, 2320));
  sonar.updateEcho(1218);
  car.setFrontBlocked(sonar.blocked());
  assert(car.motion == Motion::Stopped);
  assert(!car.handle(0, 0x18, true, 2321));
  assert(car.handle(0, 0x18, false, 2322));

  // At boot, no echo is not an obstacle; the car still needs a fresh IR key.
  car2::ObstacleGuard unmeasured;
  RemoteControl startup;
  unmeasured.updateEcho(0);
  startup.setFrontBlocked(unmeasured.blocked());
  assert(startup.motion == Motion::Stopped);
  assert(startup.handle(0, 0x18, false, 0));

  puts("PASS: IR controls, all-direction brake at <=20cm, clear above 20cm, no-echo preserves state, no automatic restart, remote timeout/wraparound");
}
