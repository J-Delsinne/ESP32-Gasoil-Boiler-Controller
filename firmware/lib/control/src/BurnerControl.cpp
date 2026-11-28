#include "BurnerControl.h"

namespace control {

void BurnerControl::switchTo(bool on, Seconds now) {
  if (on == on_) return;
  if (on_) runAccum_ += now - since_;
  if (on) starts_++;
  on_ = on;
  since_ = now;
  everSwitched_ = true;
}

void BurnerControl::forceOff(Seconds now) { switchTo(false, now); }

bool BurnerControl::update(const BurnerSettings& s, Seconds now, float temp, float target, float limitTemp) {
  if (!validTemp(temp)) {
    forceOff(now);
    return false;
  }
  bool demand = validTemp(target);
  float tgt = demand ? (target < s.maxTemp ? target : s.maxTemp) : 0.0f;
  Seconds elapsed = now - since_;
  bool limitHot = validTemp(limitTemp) && limitTemp >= s.maxTemp;

  if (on_) {
    bool reached = !demand || temp >= tgt;
    bool tooHot = temp >= s.maxTemp || limitHot || (demand && temp >= tgt + s.maxOvershoot);
    if (tooHot || (reached && elapsed >= s.minOn)) switchTo(false, now);
  } else {
    bool rested = !everSwitched_ || elapsed >= s.minOff;
    if (demand && rested && !limitHot && temp <= tgt - s.hysteresis) switchTo(true, now);
  }
  return on_;
}

}  // namespace control
