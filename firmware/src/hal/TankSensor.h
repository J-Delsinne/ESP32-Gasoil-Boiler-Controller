#pragma once
#include <Arduino.h>

#include "../Pins.h"
#include "A02Parser.h"

// A02YYUW ultrasone sensor (UART automatic, 9600 baud) bovenop de tank.
// Geeft de mediaan van de laatste metingen, zodat één uitschieter niet doorkomt.
class TankUltrasonic {
 public:
  void begin() { TANK_SERIAL.begin(9600, SERIAL_8N1, PIN_TANK_RX, PIN_TANK_TX); }

  void loop() {
    while (TANK_SERIAL.available()) {
      if (!parser_.feed((uint8_t)TANK_SERIAL.read())) continue;
      uint16_t mm = parser_.millimeters();
      if (mm < 30 || mm > 4500) continue;  // buiten het meetbereik van de sensor
      samples_[next_] = mm;
      next_ = (next_ + 1) % kSamples;
      if (count_ < kSamples) count_++;
      lastValid_ = millis();
      seen_ = true;
    }
  }

  // Afstand tot het vloeistofoppervlak in cm, NAN als de sensor zwijgt.
  float distanceCm() const {
    if (!seen_ || millis() - lastValid_ > 10000 || count_ == 0) return NAN;
    uint16_t sorted[kSamples];
    for (uint8_t i = 0; i < count_; i++) sorted[i] = samples_[i];
    for (uint8_t i = 1; i < count_; i++) {
      uint16_t v = sorted[i];
      int8_t j = i - 1;
      while (j >= 0 && sorted[j] > v) {
        sorted[j + 1] = sorted[j];
        j--;
      }
      sorted[j + 1] = v;
    }
    return sorted[count_ / 2] / 10.0f;
  }

 private:
  static const uint8_t kSamples = 9;
  control::A02Parser parser_;
  uint16_t samples_[kSamples];
  uint8_t next_ = 0;
  uint8_t count_ = 0;
  uint32_t lastValid_ = 0;
  bool seen_ = false;
};
