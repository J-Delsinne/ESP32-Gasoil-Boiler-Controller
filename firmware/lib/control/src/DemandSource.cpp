#include "DemandSource.h"

namespace control {

bool DemandSource::roomDemand(const DemandSettings& s, const DemandInputs& in) {
  float sp = in.scheduleActive ? s.comfortTemp : s.ecoTemp;
  if (in.roomTemp <= sp - s.roomHysteresis) roomDemand_ = true;
  else if (in.roomTemp >= sp) roomDemand_ = false;
  return roomDemand_;
}

DemandResult DemandSource::update(const DemandSettings& s, Seconds now, const DemandInputs& in) {
  DemandResult r;
  bool roomOk = validTemp(in.roomTemp);
  if (!roomOk) roomDemand_ = false;

  switch (s.mode) {
    case DemandMode::Thermostat:
      r.demand = in.thermostatContact;
      r.source = ActiveSource::Thermostat;
      return r;
    case DemandMode::HomeAssistant:
      if (in.haSeen && now - in.haLastSeen < s.haTimeout) {
        r.demand = in.haDemand;
        r.source = ActiveSource::HomeAssistant;
        return r;
      }
      break;
    case DemandMode::RoomSensor:
      if (roomOk) {
        r.demand = roomDemand(s, in);
        r.source = ActiveSource::RoomSensor;
        return r;
      }
      break;
  }

  // De gekozen bron is niet beschikbaar.
  r.degraded = true;
  switch (s.fallback) {
    case FallbackMode::Thermostat:
      r.demand = in.thermostatContact;
      r.source = ActiveSource::Thermostat;
      break;
    case FallbackMode::RoomSensor:
      if (roomOk) {
        r.demand = roomDemand(s, in);
        r.source = ActiveSource::RoomSensor;
      }
      break;
    case FallbackMode::AlwaysOn:
      r.demand = true;
      r.source = ActiveSource::AlwaysOn;
      break;
    case FallbackMode::Off:
      break;
  }
  return r;
}

}  // namespace control
