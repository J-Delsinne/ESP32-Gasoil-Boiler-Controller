#pragma once
#include "Types.h"

namespace control {

// Ontleedt de seriële stroom van de A02YYUW ultrasone sensor (UART automatic).
// Frame van 4 bytes: 0xFF, hoog, laag, controlesom = (0xFF + hoog + laag) & 0xFF.
class A02Parser {
 public:
  // Geeft true zodra er een geldige meting klaar is.
  bool feed(uint8_t b) {
    if (pos_ == 0 && b != 0xFF) return false;
    buf_[pos_++] = b;
    if (pos_ < 4) return false;
    pos_ = 0;
    if ((uint8_t)(buf_[0] + buf_[1] + buf_[2]) != buf_[3]) return false;
    mm_ = (uint16_t)((buf_[1] << 8) | buf_[2]);
    return true;
  }

  uint16_t millimeters() const { return mm_; }

 private:
  uint8_t buf_[4] = {0, 0, 0, 0};
  uint8_t pos_ = 0;
  uint16_t mm_ = 0;
};

}  // namespace control
