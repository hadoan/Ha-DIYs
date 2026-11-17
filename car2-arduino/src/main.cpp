#include <Arduino.h>

#define DECODE_NEC
#include <IRremote.hpp>
#include "remote_control.h"
#include "obstacle_guard.h"

// Classic Nano / Uno: IRremote uses Timer2; motor PWM D5/D6 uses Timer0.
constexpr uint8_t IR_RECEIVE_PIN = A0;
constexpr uint8_t SONAR_TRIG = A1;
constexpr uint8_t SONAR_ECHO = A2;
constexpr uint32_t SONAR_INTERVAL_MS = 65;
constexpr uint32_t SONAR_TIMEOUT_US = 25000;
constexpr uint8_t STBY = 8;
constexpr uint8_t AIN1 = 2;
constexpr uint8_t AIN2 = 3;
constexpr uint8_t PWMA = 5;
constexpr uint8_t BIN1 = 4;
constexpr uint8_t BIN2 = 7;
constexpr uint8_t PWMB = 6;

// Current wiring confirmed by the owner: STBY is wired exclusively to D8.
// Set false only for STBY wired to VCC (5 V), with D8 disconnected.
constexpr bool USE_STBY_PIN = true;
// Motor A is assumed to be the left wheel, Motor B the right wheel.
constexpr bool MOTOR_A_REVERSED = false;
constexpr bool MOTOR_B_REVERSED = false;

car2::RemoteControl control;
car2::ObstacleGuard obstacle;
uint32_t receivedFrames = 0;

void driveMotor(uint8_t in1, uint8_t in2, uint8_t pwm, int16_t power) {
  if (power == 0) {
    // TB6612FNG short brake: IN1=IN2=HIGH, STBY stays HIGH.
    // Do not lower STBY here: standby would let the wheel coast.
    digitalWrite(in1, HIGH);
    digitalWrite(in2, HIGH);
    analogWrite(pwm, 0);
    return;
  }
  digitalWrite(in1, power > 0 ? HIGH : LOW);
  digitalWrite(in2, power < 0 ? HIGH : LOW);
  analogWrite(pwm, power < 0 ? -power : power);
}

void applyMotors() {
  static int16_t previousA = 32767;
  static int16_t previousB = 32767;
  int16_t a = control.leftPower();
  int16_t b = control.rightPower();
  if (MOTOR_A_REVERSED) a = -a;
  if (MOTOR_B_REVERSED) b = -b;
  if (a == previousA && b == previousB) return;
  // Remove drive before changing direction on either channel.
  analogWrite(PWMA, 0);
  analogWrite(PWMB, 0);
  driveMotor(AIN1, AIN2, PWMA, a);
  driveMotor(BIN1, BIN2, PWMB, b);
  previousA = a;
  previousB = b;
  Serial.print(F("MOTORS A="));
  Serial.print(a);
  Serial.print(F(" B="));
  Serial.println(b);
}

void printSonarStatus() {
  Serial.print(F("SONAR "));
  if (obstacle.valid) {
    Serial.print(obstacle.distanceMm / 10);
    Serial.print('.');
    Serial.print(obstacle.distanceMm % 10);
    Serial.print(F("cm "));
  } else {
    Serial.print(F("NO_ECHO "));
  }
  if (obstacle.blocked()) Serial.println(F("FRONT_BLOCKED"));
  else Serial.println(obstacle.valid ? F("CLEAR") : F("NOT_BLOCKED"));
}

void updateObstacle() {
  static bool measured = false;
  static uint32_t lastPingAt = 0;
  static uint32_t lastReportAt = 0;
  static bool previousBlocked = false;
  uint32_t now = millis();
  if (!measured || uint32_t(now - lastPingAt) >= SONAR_INTERVAL_MS) {
    measured = true;
    lastPingAt = now;
    digitalWrite(SONAR_TRIG, LOW);
    delayMicroseconds(2);
    digitalWrite(SONAR_TRIG, HIGH);
    delayMicroseconds(10);
    digitalWrite(SONAR_TRIG, LOW);
    // Bounded to 25 ms; interrupts stay enabled so IR reception keeps working.
    const uint32_t echoMicros = pulseIn(SONAR_ECHO, HIGH, SONAR_TIMEOUT_US);
    now = millis();
    obstacle.updateEcho(echoMicros);
  }
  const bool blocked = obstacle.blocked();
  if (control.setFrontBlocked(blocked)) {
    applyMotors();
    Serial.println(F("STOP: measured obstacle <=20cm"));
  }
  if (blocked != previousBlocked || uint32_t(now - lastReportAt) >= 500) {
    printSonarStatus();
    previousBlocked = blocked;
    lastReportAt = now;
  }
}

void printHelp() {
  Serial.println(F("Car2 ELEGOO IR ready; receiver=A0; boot=STOP"));
  Serial.println(F("Hold 2/up=forward, 8/down=back, 4/<<=left, 6/>>=right"));
  Serial.println(F("5/FUNC/POWER/PLAY/0=STOP; VOL+/-=speed; release timeout=350ms"));
  Serial.println(F("Serial S or !=STOP; ?=status."));
  Serial.println(F("HC-SR04 TRIG=A1 ECHO=A2; stop<=20cm, clear>20cm; brake ALL directions."));
  Serial.println(F("NO_ECHO keeps last obstacle state; no additional sensor-timeout stop."));
  printSonarStatus();
  if (USE_STBY_PIN) {
    Serial.print(F("STBY controlled by D8; readback="));
    Serial.println(digitalRead(STBY) == HIGH ? F("HIGH") : F("LOW"));
  } else {
    Serial.println(F("STBY wired to 5V, D8 disconnected."));
  }
  Serial.print(F("IR frames="));
  Serial.print(receivedFrames);
  Serial.print(F(" speed="));
  Serial.println(control.speed);
}

void setup() {
  // Drive all motor inputs LOW before enabling reception or standby control.
  const uint8_t motorPins[] = {AIN1, AIN2, PWMA, BIN1, BIN2, PWMB};
  for (uint8_t pin : motorPins) {
    digitalWrite(pin, LOW);
    pinMode(pin, OUTPUT);
  }
  digitalWrite(STBY, LOW);
  pinMode(STBY, USE_STBY_PIN ? OUTPUT : INPUT);
  digitalWrite(SONAR_TRIG, LOW);
  pinMode(SONAR_TRIG, OUTPUT);
  pinMode(SONAR_ECHO, INPUT);
  Serial.begin(115200);
  applyMotors();
  if (USE_STBY_PIN) digitalWrite(STBY, HIGH);
  IrReceiver.begin(IR_RECEIVE_PIN, DISABLE_LED_FEEDBACK);
  printHelp();
}

void loop() {
  updateObstacle();
  if (control.tick(millis())) {
    applyMotors();
    Serial.println(F("STOP: IR release/timeout"));
  }

  if (IrReceiver.decode()) {
    const auto frame = IrReceiver.decodedIRData;
    IrReceiver.resume();
    ++receivedFrames;
    const bool valid = (frame.protocol == NEC || frame.protocol == NEC2) &&
        !(frame.flags & (IRDATA_FLAGS_PARITY_FAILED | IRDATA_FLAGS_WAS_OVERFLOW));
    const bool accepted = valid && control.handle(
        frame.address, frame.command, frame.flags & IRDATA_FLAGS_IS_REPEAT, millis());
    applyMotors();
    Serial.print(F("IR address=0x"));
    Serial.print(frame.address, HEX);
    Serial.print(F(" command=0x"));
    Serial.print(frame.command, HEX);
    Serial.print(F(" repeat="));
    Serial.print(bool(frame.flags & IRDATA_FLAGS_IS_REPEAT));
    Serial.println(accepted ? F(" accepted") : F(" ignored"));
  }

  // USB stop is available without replacing the firmware again.
  while (Serial.available()) {
    const char command = Serial.read();
    if (command == 'S' || command == 's' || command == '!') {
      control.stop();
      applyMotors();
      Serial.println(F("STOP: USB"));
    } else if (command == '?') {
      printHelp();
    }
  }
}
