#pragma once
#include "Types.h"

namespace control {

struct DhwSettings {
  bool enabled = true;
  float setpoint = 55.0f;        // gewenste temperatuur binnen het tijdschema
  float ecoSetpoint = 40.0f;     // ondergrens buiten het tijdschema
  float hysteresis = 7.0f;       // laden start onder (setpoint - hysteresis)
  float boilerBoost = 15.0f;     // keteldoel tijdens laden = setpoint + boost
  bool priority = true;          // CV-pomp uit tijdens het laden
  Seconds maxChargeTime = 45 * 60;
  Seconds lockoutAfterTimeout = 30 * 60;  // pauze na een afgebroken lading
  bool legionellaEnabled = true;
  float legionellaTemp = 62.0f;
  float pumpOnDelta = 5.0f;      // boilerpomp aan als ketel zoveel warmer is dan het vat
  float pumpOffDelta = 2.0f;
  float maxTemp = 68.0f;         // boven deze temperatuur geen restwarmte meer naar het vat
};

// Welke temperatuur het buffervat nu moet halen, en waarom.
enum class DhwReason : uint8_t {
  None,        // warm water staat uit of de sensor ontbreekt
  Comfort,     // binnen het tijdschema: de gewone temperatuur
  Eco,         // buiten het tijdschema: de ondergrens
  Legionella,  // de wekelijkse legionellacyclus
};

// Beslist wanneer het sanitair buffervat geladen moet worden.
class DhwControl {
 public:
  // scheduleActive: tijdschema vraagt comforttemperatuur.
  // legionellaWindow: het wekelijkse legionella-venster is open.
  bool update(const DhwSettings& s, Seconds now, float temp, bool scheduleActive,
              bool legionellaWindow);
  void reset();

  bool charging() const { return charging_; }
  bool lockedOut() const { return lockedOut_; }
  float activeSetpoint() const { return activeSetpoint_; }
  DhwReason reason() const { return reason_; }

 private:
  DhwReason reason_ = DhwReason::None;
  bool charging_ = false;
  bool lockedOut_ = false;
  bool legionellaDone_ = false;
  Seconds chargeStart_ = 0;
  Seconds lockoutStart_ = 0;
  float activeSetpoint_ = 0.0f;
};

}  // namespace control
