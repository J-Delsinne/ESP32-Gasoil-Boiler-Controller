// Uitleg in gewone taal van wat de sturing nu doet en waarom.
// Gebruikt door Home Assistant (Mqtt.cpp) en de seriële console (main.cpp).
// De webinterface maakt haar eigen tekst uit de velden onder "why" van /api/status.
#ifdef ARDUINO
#include "App.h"

using namespace control;

namespace {

const char* sourceName(ActiveSource s) {
  switch (s) {
    case ActiveSource::HomeAssistant: return "Home Assistant";
    case ActiveSource::RoomSensor: return "eigen kamersensor";
    case ActiveSource::Thermostat: return "kamerthermostaat";
    case ActiveSource::AlwaysOn: return "altijd aan";
    case ActiveSource::None: break;
  }
  return "geen bron";
}

// Naar boven afgerond op minuten: zo verandert de tekst niet elke seconde.
String minutes(Seconds s) { return String((s + 59) / 60) + " min"; }

// Waarom de brander nu aan of uit is, als aanvulling bij een lopende warmtevraag.
String burnerNote() {
  if (lastOut.burner) return ", brander aan";
  if (lastOut.burnerRestLeft > 0) return String(", brander start over ") + minutes(lastOut.burnerRestLeft);
  return ", ketel warm genoeg";
}

}  // namespace

String explainChDemand() {
  const Outputs& o = lastOut;
  if (o.state == State::Manual) return "De oude thermostaten sturen";
  switch (o.chBlock) {
    case ChBlock::ModeOff: return "Uit: stand Uit";
    case ChBlock::DhwOnly: return "Uit: stand Alleen warm water";
    case ChBlock::Summer: return "Uit: zomerstand";
    default: break;
  }
  if (o.demandSource == ActiveSource::None) return "Geen bron beschikbaar";
  String source = sourceName(o.demandSource);
  if (o.faults & FaultDemandFallback) source += " (reserve)";
  if (!o.chRequest) return String("Geen vraag, bron: ") + source;
  String t = String("Vraag van ") + source;
  if (o.chBlock == ChBlock::DhwPriority) t += ", wacht op warm water";
  else if (o.chPumpWaiting) t += ", pomp wacht op warme ketel";
  return t;
}

String explainDhwDemand() {
  const Outputs& o = lastOut;
  if (o.state == State::Manual) return "De oude thermostaten sturen";
  if (cfg.settings.mode == Mode::Off) return "Uit: stand Uit";
  if (!cfg.settings.dhw.enabled) return "Uitgeschakeld";
  if (live.unstable & UnstableDhw) return "Sensor onbetrouwbaar";
  if (o.faults & FaultDhwSensor) return "Sensor ontbreekt";
  if (o.dhwReason == DhwReason::None) return "Niet actief";
  String t;
  if (o.faults & FaultDhwTimeout) t = "Pauze na te lange lading, gewenst ";
  else t = o.dhwCharging ? "Laden tot " : "Geen vraag, gewenst ";
  t += String(o.dhwSetpoint, 0) + " °C";
  if (o.dhwReason == DhwReason::Legionella) t += " (legionellacyclus)";
  else if (o.dhwReason == DhwReason::Eco) t += " (buiten het tijdschema)";
  return t;
}

String explainActivity() {
  const Outputs& o = lastOut;
  switch (o.state) {
    case State::Off: return "Uit";
    case State::Manual: return "Manueel: de oude thermostaten sturen de ketel";
    case State::Fault:
      if (o.faults & FaultNoHeatRise) return "Storing: ketel warmt niet op, brander vergrendeld";
      if (o.faults & FaultBoilerMismatch) return "Storing: ketelsensor klopt niet met de aanvoer, brander geblokkeerd";
      if (o.faults & FaultBoilerUnstable) return "Storing: ketelsensor onbetrouwbaar, brander geblokkeerd";
      if (o.faults & FaultBoilerSensor) return "Storing: geen ketelsensor, brander geblokkeerd";
      if (o.faults & FaultOverheat) return "Storing: ketel te warm";
      if (o.faults & FaultBurnerLockout) return "Storing: brander in storing";
      return "Storing";
    case State::Frost: return "Vorstbeveiliging";
    case State::Standby: return "Stand-by: geen warmtevraag";
    case State::DhwCharge: return String("Warm water laden") + burnerNote();
    case State::Heating:
      return String("Verwarmen op vraag van ") + sourceName(o.demandSource) +
             ((o.faults & FaultDemandFallback) ? " (reserve)" : "") + burnerNote();
    case State::PostRun:
      if (o.burner && o.burnerMinOnLeft > 0) return String("Nadraai: brander dooft over ") + minutes(o.burnerMinOnLeft);
      if (o.postRunLeft > 0) {
        return String(o.chPump || o.dhwPump ? "Nadraai: pomp draait nog " : "Nadraai: nog ") + minutes(o.postRunLeft);
      }
      return "Nadraai";
  }
  return "";
}
#endif
