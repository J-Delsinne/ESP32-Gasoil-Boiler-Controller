#pragma once
#include <Arduino.h>

// Digitale ingang via een 230 V-optocouplermodule (standaard laag = spanning aanwezig).
// Zo'n module geeft bij wisselspanning vaak een pulserend signaal; de ingang
// telt daarom als actief zolang er in de laatste 200 ms een actief niveau was.
//
// GPIO 34-39 hebben geen interne pull-up: een niet-aangesloten ingang zweeft en
// moet uitgeschakeld blijven in de instellingen.
class OptoInput {
 public:
  explicit OptoInput(uint8_t pin) : pin_(pin) {}

  void begin() { pinMode(pin_, INPUT); }

  void setActiveHigh(bool high) {
    if (high != activeHigh_) {
      activeHigh_ = high;
      seen_ = false;
    }
  }

  void loop() {
    if (digitalRead(pin_) == (activeHigh_ ? HIGH : LOW)) {
      lastActive_ = millis();
      seen_ = true;
    }
  }

  bool active() const { return seen_ && millis() - lastActive_ < 200; }

 private:
  uint8_t pin_;
  bool activeHigh_ = false;
  uint32_t lastActive_ = 0;
  bool seen_ = false;
};
