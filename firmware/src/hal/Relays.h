#pragma once
#include <Arduino.h>

#include "../Pins.h"

// Relaisbord TS0012: een ingang laag trekken schakelt het relais in.
// De pinnen staan in open-drain: "uit" is zwevend, net als bij een ESP in reset,
// zodat een relais nooit ongewild aantrekt.
class Relays {
 public:
  static const uint8_t kCount = sizeof(PIN_RELAY) / sizeof(PIN_RELAY[0]);

  void begin() {
    for (uint8_t i = 0; i < kCount; i++) {
      digitalWrite(PIN_RELAY[i], HIGH);
      pinMode(PIN_RELAY[i], OUTPUT_OPEN_DRAIN);
      digitalWrite(PIN_RELAY[i], HIGH);
      state_[i] = false;
      pulseEnd_[i] = 0;
    }
  }

  void set(uint8_t channel, bool on) {
    if (channel >= kCount) return;
    state_[channel] = on;
    digitalWrite(PIN_RELAY[channel], on ? LOW : HIGH);
  }

  bool get(uint8_t channel) const { return channel < kCount && state_[channel]; }

  void allOff() {
    for (uint8_t i = 0; i < kCount; i++) {
      set(i, false);
      pulseEnd_[i] = 0;
    }
  }

  // Relais kort inschakelen om de bedrading te testen.
  void pulse(uint8_t channel, uint32_t ms) {
    if (channel >= kCount) return;
    set(channel, true);
    pulseEnd_[channel] = millis() + ms;
    if (pulseEnd_[channel] == 0) pulseEnd_[channel] = 1;
  }

  void loop() {
    for (uint8_t i = 0; i < kCount; i++) {
      if (pulseEnd_[i] != 0 && (int32_t)(millis() - pulseEnd_[i]) >= 0) {
        pulseEnd_[i] = 0;
        set(i, false);
      }
    }
  }

 private:
  bool state_[kCount];
  uint32_t pulseEnd_[kCount];
};
