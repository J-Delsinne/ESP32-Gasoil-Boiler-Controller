#include "DhwControl.h"

namespace control {

void DhwControl::reset() {
  charging_ = false;
  lockedOut_ = false;
  reason_ = DhwReason::None;
}

bool DhwControl::update(const DhwSettings& s, Seconds now, float temp, bool scheduleActive,
                        bool legionellaWindow) {
  if (!s.enabled || !validTemp(temp)) {
    charging_ = false;
    reason_ = DhwReason::None;
    return false;
  }

  if (!legionellaWindow) legionellaDone_ = false;
  bool legio = s.legionellaEnabled && legionellaWindow && !legionellaDone_;

  float sp = scheduleActive ? s.setpoint : s.ecoSetpoint;
  reason_ = scheduleActive ? DhwReason::Comfort : DhwReason::Eco;
  if (legio && s.legionellaTemp > sp) {
    sp = s.legionellaTemp;
    reason_ = DhwReason::Legionella;
  }
  activeSetpoint_ = sp;

  if (temp >= sp) {
    if (legio) legionellaDone_ = true;
    charging_ = false;
    return false;
  }

  if (charging_) {
    if (now - chargeStart_ >= s.maxChargeTime) {
      charging_ = false;
      lockedOut_ = true;
      lockoutStart_ = now;
    }
  } else {
    if (lockedOut_ && now - lockoutStart_ >= s.lockoutAfterTimeout) lockedOut_ = false;
    bool need = legio || temp <= sp - s.hysteresis;
    if (need && !lockedOut_) {
      charging_ = true;
      chargeStart_ = now;
    }
  }
  return charging_;
}

}  // namespace control
