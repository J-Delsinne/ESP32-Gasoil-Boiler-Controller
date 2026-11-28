#pragma once
#include "Types.h"

namespace control {

struct BurnerSettings {
  float hysteresis = 6.0f;    // brander aan onder (doel - hysteresis)
  float maxOvershoot = 5.0f;  // boven (doel + overshoot) stopt de brander ook binnen de minimale looptijd
  float maxTemp = 85.0f;      // softwarematige maximum keteltemperatuur
  Seconds minOn = 120;        // minimale looptijd (anti-pendel)
  Seconds minOff = 180;       // minimale rusttijd (anti-pendel)
};

// Aan/uit-regeling van de brander op keteltemperatuur.
class BurnerControl {
 public:
  // target = gewenste keteltemperatuur, NAN = geen warmtevraag.
  // limitTemp = een tweede meting van het ketelwater (de aanvoer), NAN = geen. Er wordt niet op
  // geregeld, maar haalt ze het maximum, dan stopt de brander ook.
  bool update(const BurnerSettings& s, Seconds now, float temp, float target, float limitTemp = NAN);
  void forceOff(Seconds now);

  bool isOn() const { return on_; }
  uint32_t starts() const { return starts_; }
  uint32_t runSeconds(Seconds now) const { return runAccum_ + (on_ ? now - since_ : 0); }

  // Voor de uitleg in de interface: hoe lang de anti-pendeltijden nog lopen.
  // De brander moet nog zo lang aanblijven (0 = mag uit).
  Seconds minOnLeft(const BurnerSettings& s, Seconds now) const {
    return on_ && now - since_ < s.minOn ? s.minOn - (now - since_) : 0;
  }
  // De brander mag pas na deze rusttijd weer starten (0 = mag aan).
  Seconds restLeft(const BurnerSettings& s, Seconds now) const {
    return !on_ && everSwitched_ && now - since_ < s.minOff ? s.minOff - (now - since_) : 0;
  }

 private:
  void switchTo(bool on, Seconds now);

  bool on_ = false;
  bool everSwitched_ = false;
  Seconds since_ = 0;
  uint32_t starts_ = 0;
  uint32_t runAccum_ = 0;
};

}  // namespace control
