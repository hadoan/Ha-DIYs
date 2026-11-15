#include <Arduino.h>

// Stop both channels, including when STBY is wired directly to 5 V.
// Leave D8 as an input so it cannot fight a hardwired STBY supply.
const uint8_t motorPins[] = {2, 3, 4, 5, 6, 7};

void setup() {
  pinMode(8, INPUT);
  for (uint8_t pin : motorPins) {
    digitalWrite(pin, LOW);
    pinMode(pin, OUTPUT);
  }
  Serial.begin(115200);
  Serial.println(F("Car2 STOP firmware: PWMA=0, PWMB=0; no automatic restart"));
}

void loop() {
  // Remain stopped after reset and power cycling.
}
