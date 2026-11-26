#pragma once
#include "Types.h"

namespace control {

// Waar de CV-warmtevraag vandaan komt (kiesbaar in de interface).
enum class DemandMode : uint8_t { HomeAssistant, RoomSensor, Thermostat };

// Wat er gebeurt als de gekozen bron wegvalt (HA onbereikbaar, sensor defect).
enum class FallbackMode : uint8_t { Thermostat, RoomSensor, AlwaysOn, Off };

enum class ActiveSource : uint8_t { HomeAssistant, RoomSensor, Thermostat, AlwaysOn, None };

struct DemandSettings {
  DemandMode mode = DemandMode::Thermostat;
  FallbackMode fallback = FallbackMode::Thermostat;
  Seconds haTimeout = 600;      // zonder bericht van HA binnen deze tijd -> terugval
  float comfortTemp = 20.5f;    // kamersetpoint binnen het tijdschema (eigen sensor)
  float ecoTemp = 17.0f;        // kamersetpoint buiten het tijdschema
  float roomHysteresis = 0.3f;
};

struct DemandInputs {
  bool haDemand = false;        // laatste warmtevraag van Home Assistant
  bool haSeen = false;          // ooit een bericht van HA ontvangen
  Seconds haLastSeen = 0;
  float roomTemp = NAN;         // eigen kamersensor
  bool scheduleActive = true;   // CV-tijdschema vraagt comfort
  bool thermostatContact = false;  // bestaande kamerthermostaat
};

struct DemandResult {
  bool demand = false;
  ActiveSource source = ActiveSource::None;
  bool degraded = false;        // de gekozen bron is weggevallen, terugval actief
};

class DemandSource {
 public:
  DemandResult update(const DemandSettings& s, Seconds now, const DemandInputs& in);

 private:
  bool roomDemand(const DemandSettings& s, const DemandInputs& in);
  bool roomDemand_ = false;
};

}  // namespace control
