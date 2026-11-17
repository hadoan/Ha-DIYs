# Arduino Nano / Uno car with ELEGOO IR remote and HC-SR04 obstacle stop

The classic ATmega328P Nano receives the ELEGOO 21-key remote on **A0** using
IRremote **4.7.1** (NEC / NEC2, address `0x00`). The car boots stopped. Hold a
direction key to drive; releasing it or losing reception stops the motors after
350 ms. A front-facing HC-SR04 brakes both motors in every direction at 20 cm.
The previous automatic motor test is no longer run.

Lift the wheels for the first direction check. Actual forward direction depends
on motor polarity and which motor is installed on each side.

## Wiring

Disconnect USB and motor power before changing wiring. Use the labeled pins,
not physical header positions.

| TB6612FNG pin | Classic Arduino Nano / Uno connection |
| --- | --- |
| STBY | **D8** (driver enable) |
| AIN1 | D2 |
| AIN2 | D3 |
| PWMA | D5 |
| BIN1 | D4 |
| BIN2 | D7 |
| PWMB | D6 |
| VCC | Arduino 5V |
| GND | Arduino GND and motor-supply negative |
| VM | Motor-supply positive |

| KY-022 / ELEGOO IR receiver pin | Nano / Uno connection |
| --- | --- |
| S / OUT | **A0** |
| + / VCC | Arduino **5V** |
| - / GND | Arduino **GND** |

| HC-SR04 pin | Nano / Uno connection |
| --- | --- |
| VCC | Arduino **5V** |
| TRIG | **A1** |
| ECHO | **A2** |
| GND | Arduino **GND** |

The classic 5 V Nano / Uno accepts the HC-SR04's 5 V ECHO signal directly.
Point the sensor toward the front of the car. Its supply uses Arduino 5 V,
separate from the motor supply at VM. A0 remains the IR input; A1 and A2 are
used as digital trigger/output and echo/input pins.

Read the receiver's own pin labels; physical order varies between modules.
Power the receiver from the Arduino logic supply. Motor A connects to AO1/AO2
and is assumed to be the **left** wheel. Motor B connects to BO1/BO2 and is
assumed to be the **right** wheel. All grounds must be common.

The current wiring has STBY connected exclusively to D8. The firmware starts
with both motors stopped, then drives D8 HIGH to enable the driver. Startup
status reports the D8 digital readback. `USE_STBY_PIN = true` in `src/main.cpp`
matches this wiring. Only for STBY wired directly to VCC / 5 V instead, disconnect
D8 and set `USE_STBY_PIN = false`. Do not drive D8 LOW against a direct 5 V
connection.

VCC is 5 V logic; VM is a separate supply that must suit the motors. Toshiba
specifies VM from 2.5 V up to (but excluding) 4.5 V without PWM at up to 0.4 A
per channel. This PWM firmware therefore uses VM of at least 4.5 V with suitable
motors. Do not power the motors through the Arduino 5 V pin. See the
[TB6612FNG datasheet, Operating Range](https://toshiba.semicon-storage.com/info/TB6612FNG_datasheet_en_20141001.pdf?did=10660&prodName=TB6612FNG).

## Remote keys

| Key | Action | NEC command byte |
| --- | --- | --- |
| **2** or **up arrow** | Hold to drive forward | `0x18` / `0x09` |
| **8** or **down arrow** | Hold to drive backward | `0x52` / `0x07` |
| **4** or **<<** | Hold to turn left (left wheel stopped) | `0x08` / `0x44` |
| **6** or **>>** | Hold to turn right (right wheel stopped) | `0x5A` / `0x43` |
| **5**, **FUNC/STOP**, **POWER**, **PLAY/PAUSE**, **0** | Stop | `0x1C`, `0x47`, `0x45`, `0x40`, `0x16` |
| **VOL+ / VOL-** | Increase / decrease PWM speed by 25 per distinct press | `0x46` / `0x15` |

Speed starts at 100 on the 0–255 PWM range and is limited to 50–255. A speed
key never starts a stopped car. Direction repeats keep movement active; repeats
cannot restart movement after STOP or timeout. Wrong addresses, invalid frames
and unmapped keys do not refresh the direction timeout.

This uses the standard ELEGOO 21-key profile already documented in
`../AlbertMicro/README.md`. Codes 1/2/3 were previously observed on that project;
other keys and this car's receiver/motor response need physical verification.
Decoded addresses and commands are printed at 115200 baud for diagnosis.

If one wheel runs backward, change `MOTOR_A_REVERSED` or `MOTOR_B_REVERSED` in
`src/main.cpp`, or swap that motor's output wires with power disconnected.
If left/right are exchanged, check that channel A is the left wheel.

## Obstacle stop

At **20 cm or less**, the first close reading immediately brakes **both motors
in every direction, including reverse**, before processing further IR commands.
It does not wait for the 350 ms remote-release timeout or a second close reading.
All directions stay blocked until the next **valid reading above 20 cm**.
There is no 25 cm clearance threshold and no second-reading requirement.

Stopped channels use the TB6612FNG's **short brake** mode: both direction inputs
HIGH, PWM LOW, and STBY HIGH. This applies electrical braking to each wheel.
The stop occurs as soon as a measurement detects the obstacle; ultrasound is
sampled every 65 ms, so detection is not continuous or zero-latency.

**Only valid readings of 20 cm or less introduce an obstacle stop**.
Missing or out-of-range echoes retain the last obstacle state:
they do not stop a previously unblocked car, and they cannot release a stop
caused by a close object. Before the first valid reading no obstacle is assumed;
the car still boots stopped and needs a fresh direction key to move. There is
no extra ultrasonic timeout stop. The separate 350 ms IR-release timeout and
manual STOP controls still apply.

Removing an obstacle does not restart the car: release and press the direction
key again after a valid reading above 20 cm. `STOP_MM` in
`src/obstacle_guard.h` sets the 20 cm threshold.

The sensor is triggered every 65 ms with a 10 us pulse. Each echo read is bounded
to 25 ms; interrupts remain enabled for IR reception. Distances are reported at
115200 baud every half-second and whenever the blocked state changes:
`SONAR 18.0cm FRONT_BLOCKED`, `SONAR 40.0cm CLEAR`, or
`SONAR NO_ECHO NOT_BLOCKED` / `SONAR NO_ECHO FRONT_BLOCKED` depending on the
last obstacle state. USB `?` also prints the sensor status.
The pulse timing and distance conversion follow the
[HC-SR04 datasheet](https://cdn.sparkfun.com/datasheets/Sensors/Proximity/HCSR04.pdf).

First check the reported distance with the wheels lifted. Hold 2 with a clear
path, then bring a flat object within 20 cm to check the stop. Move it beyond
20 cm and verify the wheels remain stopped until a fresh direction press.

## Build and upload

PlatformIO installs the pinned IRremote dependency from `platformio.ini`:

```sh
cd /Users/hadoan/Documents/GitHub/Ha-DIYs/car2-arduino
pio run
pio run --target upload
pio device monitor --baud 115200
```

The default `nano` environment uses the new bootloader at 115200 baud. For an
Uno, add `--environment uno` to build/upload commands. IRremote uses Timer2;
motor PWM remains on D5/D6 (Timer0), avoiding a timer conflict.

Arduino CLI can build the same `src/main.cpp` through the root sketch entry:

```sh
arduino-cli lib install IRremote@4.7.1
arduino-cli compile --fqbn arduino:avr:nano:cpu=atmega328 .
arduino-cli upload --fqbn arduino:avr:nano:cpu=atmega328 --port /dev/cu.usbserial-110 .
arduino-cli monitor --port /dev/cu.usbserial-110 --config baudrate=115200
```

Check the currently connected serial port; it can change after reconnecting.
The startup message is `Car2 ELEGOO IR ready; receiver=A0; boot=STOP`.
Send **S**, **s** or **!** over USB Serial to stop without reflashing. Send
**?** for receiver configuration, current speed, the number of received frames
and ultrasonic sensor status.

## Tests

Host tests exercise direction outputs, held-key repeats, STOP, release timeout,
address/key filtering, speed limits, immediate obstacle stops in all directions,
no automatic resume, the exact 20 cm boundary, no-echo state retention and IR
millis counter wrapping:

```sh
c++ -std=c++11 -Wall -Wextra -Werror tests/remote_control_test.cpp -o /tmp/car2-remote-test
/tmp/car2-remote-test
```

Host tests and compilation do not establish optical reception or physical motor
movement. Point the remote at the receiver and hold **2** with the wheels lifted
for the first hardware check; **5** or **FUNC/STOP** stops immediately.

Live USB checks on 2026-11-15 confirmed IR reception on A0, STBY/D8 HIGH,
and HC-SR04 distance reports on A1/A2. While direction commands were active,
readings of 12.7 cm and 5.3 cm triggered `STOP: measured obstacle <=20cm` and
`MOTORS A=0 B=0`. Held-key repeats did not resume movement after clearance.
These observations confirm the firmware's response, not an independent
measurement of wheel motion or stopping distance.

## Standalone stop firmware

`firmware/motor_stop/motor_stop.ino` holds D2–D7 LOW with no receiver or automatic
restart. D8 remains an input for hardwired STBY. This optional standalone sketch
can replace the main application if needed:

```sh
arduino-cli compile --fqbn arduino:avr:nano:cpu=atmega328 firmware/motor_stop
arduino-cli upload --fqbn arduino:avr:nano:cpu=atmega328 --port /dev/cu.usbserial-110 firmware/motor_stop
```

Uploading the main application again restores IR control, with boot STOP.
