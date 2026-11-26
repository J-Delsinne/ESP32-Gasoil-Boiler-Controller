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
  bool update(const BurnerSettings& s, Seconds now, float temp, float target);
  void forceOff(Seconds now);

  bool isOn() const { return on_; }
  uint32_t starts() const { return starts_; }
  uint32_t runSeconds(Seconds now) const { return runAccum_ + (on_ ? now - since_ : 0); }

 private:
  void switchTo(bool on, Seconds now);

  bool on_ = false;
  bool everSwitched_ = false;
  Seconds since_ = 0;
  uint32_t starts_ = 0;
  uint32_t runAccum_ = 0;
};

}  // namespace control
