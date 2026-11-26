#pragma once
#include <Arduino.h>

// Laatste 24 uur, één meting per minuut, voor de grafiek in de interface.
// Staat in het werkgeheugen en is dus leeg na een herstart.
class History {
 public:
  static const uint16_t kSize = 1440;
  static const int16_t kNone = INT16_MIN;
  enum Flag : uint8_t { Burner = 1, ChPump = 2, DhwPump = 4 };

  struct Sample {
    int16_t boiler;   // tienden van een graad
    int16_t dhw;
    int16_t outdoor;
    uint8_t flags;
  };

  void add(float boiler, float dhw, float outdoor, uint8_t flags) {
    Sample& s = data_[next_];
    s.boiler = enc(boiler);
    s.dhw = enc(dhw);
    s.outdoor = enc(outdoor);
    s.flags = flags;
    next_ = (next_ + 1) % kSize;
    if (count_ < kSize) count_++;
  }

  void clear() {
    next_ = 0;
    count_ = 0;
  }

  uint16_t count() const { return count_; }

  // Index 0 = oudste meting.
  const Sample& at(uint16_t i) const { return data_[(next_ + kSize - count_ + i) % kSize]; }

 private:
  static int16_t enc(float v) { return isnan(v) ? kNone : (int16_t)lroundf(v * 10.0f); }

  Sample data_[kSize];
  uint16_t next_ = 0;
  uint16_t count_ = 0;
};
