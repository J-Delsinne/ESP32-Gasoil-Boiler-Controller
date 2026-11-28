#pragma once
#include "Types.h"

namespace control {

// Bewaking van één temperatuursensor.
//
// Een DS18B20 met een slecht contact of een defect kan geldige berichten sturen met een
// temperatuur die niet klopt: de waarde springt dan elke meting, soms tientallen graden.
// Water in een ketel of een vat kan dat niet. Deze bewaking laat daarom alleen waarden door
// die passen bij de vorige, en verklaart de sensor onbetrouwbaar als hij blijft springen.
//
//  - Eén losse sprong: de vorige waarde blijft even gelden.
//  - Blijft de sensor afwijken, of springt hij herhaaldelijk: onbetrouwbaar (NAN).
//  - Terug vertrouwd pas nadat hij een hele tijd rustig heeft gemeten.
struct GuardSettings {
  float maxStep = 2.0f;        // zoveel mag een meting altijd van de vorige verschillen
  float maxRate = 0.5f;        // plus zoveel graden per seconde sinds die vorige meting
  Seconds holdTime = 15;       // zo lang geldt de laatste goede waarde nog na een sprong
  uint8_t maxGlitches = 2;     // meer sprongen dan dit binnen glitchWindow: onbetrouwbaar
  Seconds glitchWindow = 600;
  Seconds settleTime = 30;     // na opstarten of na wegvallen: zo lang eerst rustig meten
  Seconds stableTime = 300;    // na onbetrouwbaar: zo lang rustig meten voor hij weer telt
};

class SensorGuard {
 public:
  enum class State : uint8_t {
    Settling,  // nog geen vertrouwde waarde (opstarten, of de sensor was weg)
    Ok,
    Holding,   // de laatste meting sprong: de vorige waarde geldt nog even
    Unstable,  // de sensor springt: niet te vertrouwen
  };

  // raw = de laatste meting (NAN = geen). Geeft de waarde terug waarop geregeld mag worden,
  // of NAN als de sensor niet te vertrouwen is. Eén keer per regelstap aanroepen.
  float update(Seconds now, float raw, const GuardSettings& g = GuardSettings()) {
    if (!validTemp(raw)) {
      // Geen meting: niets om op te regelen. Een onbetrouwbare sensor blijft onbetrouwbaar.
      if (state_ != State::Unstable) state_ = State::Settling;
      hasPrev_ = false;
      return NAN;
    }

    // Rustig = elke meting past bij de vorige. Dat telt voor het opnieuw vertrouwen.
    if (!hasPrev_ || !fits(raw, prevRaw_, now - prevAt_, g)) calmSince_ = now;
    hasPrev_ = true;
    prevRaw_ = raw;
    prevAt_ = now;

    switch (state_) {
      case State::Settling:
        if (now - calmSince_ >= g.settleTime) accept(raw, now);
        break;
      case State::Unstable:
        if (now - calmSince_ >= g.stableTime) {
          glitches_ = 0;
          accept(raw, now);
        }
        break;
      case State::Ok:
        if (fits(raw, value_, now - valueAt_, g)) {
          accept(raw, now);
        } else {
          noteGlitch(now, g);
          holdSince_ = now;
          state_ = glitches_ > g.maxGlitches ? State::Unstable : State::Holding;
        }
        break;
      case State::Holding:
        if (fits(raw, value_, now - valueAt_, g)) accept(raw, now);
        else if (now - holdSince_ >= g.holdTime) state_ = State::Unstable;
        break;
    }
    return value();
  }

  // De waarde waarop geregeld mag worden, NAN als de sensor niet te vertrouwen is.
  float value() const { return state_ == State::Ok || state_ == State::Holding ? value_ : NAN; }
  State state() const { return state_; }
  bool unstable() const { return state_ == State::Unstable; }
  uint32_t glitchTotal() const { return glitchTotal_; }

 private:
  static bool fits(float a, float b, Seconds dt, const GuardSettings& g) {
    return fabsf(a - b) <= g.maxStep + g.maxRate * (float)dt;
  }
  void accept(float raw, Seconds now) {
    value_ = raw;
    valueAt_ = now;
    state_ = State::Ok;
  }
  void noteGlitch(Seconds now, const GuardSettings& g) {
    if (glitches_ == 0 || now - firstGlitchAt_ > g.glitchWindow) {
      glitches_ = 0;
      firstGlitchAt_ = now;
    }
    glitches_++;
    glitchTotal_++;
  }

  State state_ = State::Settling;
  float value_ = NAN;
  Seconds valueAt_ = 0;
  bool hasPrev_ = false;
  float prevRaw_ = NAN;
  Seconds prevAt_ = 0;
  Seconds calmSince_ = 0;
  Seconds holdSince_ = 0;
  uint8_t glitches_ = 0;
  Seconds firstGlitchAt_ = 0;
  uint32_t glitchTotal_ = 0;
};

}  // namespace control
