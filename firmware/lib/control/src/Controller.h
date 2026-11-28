#pragma once
#include "BurnerControl.h"
#include "DemandSource.h"
#include "DhwControl.h"
#include "HeatingCurve.h"
#include "TankLevel.h"
#include "Types.h"

namespace control {

enum class Mode : uint8_t {
  Off,      // alles uit, alleen vorstbeveiliging
  DhwOnly,  // alleen sanitair warm water
  Auto,     // CV + sanitair, met automatische zomerstand
};

enum class State : uint8_t { Off, Manual, Standby, DhwCharge, Heating, PostRun, Frost, Fault };

enum Fault : uint16_t {
  FaultBoilerSensor = 1 << 0,   // ketelsensor defect: brander geblokkeerd
  FaultDhwSensor = 1 << 1,      // sensor buffervat defect: sanitair uitgeschakeld
  FaultOutdoorSensor = 1 << 2,  // buitensensor defect: vaste vervangwaarde
  FaultBurnerLockout = 1 << 3,  // brander in storing
  FaultOverheat = 1 << 4,       // ketel te warm
  FaultDemandFallback = 1 << 5, // gekozen CV-vraagbron weggevallen
  FaultDhwTimeout = 1 << 6,     // buffervat niet op temperatuur binnen de maximale laadtijd
  FaultBoilerUnstable = 1 << 7, // ketelsensor springt (SensorGuard): brander geblokkeerd
  FaultNoHeatRise = 1 << 8,     // brander aan maar de ketel warmt niet op: vergrendeld tot de storing gewist is
  FaultBoilerMismatch = 1 << 9, // ketelsensor meet veel kouder dan de aanvoer: brander geblokkeerd, na een minuut vergrendeld
};

// Bewaking van de ketel. Vaste waarden, niet instelbaar in de interface.
struct SafetySettings {
  Seconds noRiseTime = 240;      // brandt de brander zonder pomp, dan moet de ketel binnen deze tijd...
  float noRiseDelta = 2.0f;      // ...minstens zoveel graden warmer worden
  float noRiseSmoothing = 30.0f; // ...gemeten op een traag gemiddelde (seconden), zodat ruis niet als opwarmen telt
  float flowAboveBoiler = 25.0f; // de ketel kan niet zoveel kouder zijn dan zijn eigen aanvoer
  Seconds flowAboveTime = 60;    // duurt dat zo lang, dan blijft de brander vergrendeld
};

// Waarom een CV-vraag niet tot verwarmen leidt.
enum class ChBlock : uint8_t {
  None,         // niets houdt de verwarming tegen
  ModeOff,      // de stand staat op Uit
  DhwOnly,      // de stand staat op alleen warm water
  Summer,       // zomerstand: het is buiten warm genoeg
  DhwPriority,  // het buffervat laadt en heeft voorrang
};

struct Settings {
  Mode mode = Mode::Auto;
  CurveSettings curve;
  BurnerSettings burner;
  DhwSettings dhw;
  DemandSettings demand;
  TankSettings tank;
  SafetySettings safety;

  float summerOutdoorTemp = 18.0f;  // boven deze buitentemperatuur geen CV
  float summerHysteresis = 1.0f;
  float outdoorFallback = 0.0f;     // gebruikt als de buitensensor wegvalt

  float chPumpReleaseTemp = 45.0f;  // CV-pomp pas vrij boven deze keteltemperatuur
  float chPumpReleaseHyst = 5.0f;
  Seconds postRun = 300;            // pomp-nadraai

  float frostBoilerTemp = 6.0f;
  float frostRoomTemp = 5.0f;
  float overheatTemp = 90.0f;

  Seconds antiSeizeInterval = 7 * 86400;  // pomp even laten draaien na lange stilstand
  Seconds antiSeizeRun = 60;
};

struct Inputs {
  Seconds now = 0;
  float boilerTemp = NAN;
  float dhwTemp = NAN;
  float outdoorTemp = NAN;
  float flowTemp = NAN;          // CV-aanvoer: tweede meting van het ketelwater, alleen als begrenzing
  bool boilerUnstable = false;   // de ketelsensor springt en is niet te vertrouwen (SensorGuard)
  bool outputsLive = true;       // de uitgangen sturen de ketel echt (niet in schaduwmodus)
  bool autoSwitch = true;        // fysieke schakelaar Auto/Manueel staat op Auto
  bool burnerLockout = false;    // storingssignaal van de brander
  bool dhwScheduleActive = true;
  bool legionellaWindow = false;
  DemandInputs demand;
};

struct Outputs {
  bool burner = false;
  bool chPump = false;
  bool dhwPump = false;
  State state = State::Standby;
  float boilerTarget = NAN;      // NAN = geen warmtevraag
  uint16_t faults = 0;
  ActiveSource demandSource = ActiveSource::None;
  bool summer = false;

  // Uitleg voor de interface: waarom de sturing doet wat ze doet. Heeft geen invloed op de regeling.
  Seconds postRunLeft = 0;           // de nadraai van de pomp loopt nog zo lang; 0 = geen nadraai
  Seconds burnerMinOnLeft = 0;       // de brander blijft nog zo lang aan (minimale looptijd)
  Seconds burnerRestLeft = 0;        // er is vraag, maar de brander mag pas na deze rusttijd starten
  bool chRequest = false;            // de actieve bron vraagt CV-warmte
  ChBlock chBlock = ChBlock::None;   // waarom die vraag niet gevolgd wordt
  bool chPumpWaiting = false;        // er wordt verwarmd, maar de CV-pomp wacht tot de ketel warm genoeg is
  bool dhwCharging = false;          // het buffervat wordt geladen
  DhwReason dhwReason = DhwReason::None;
  float dhwSetpoint = NAN;           // de temperatuur die het buffervat nu moet halen
};

class Controller {
 public:
  Outputs update(const Settings& s, const Inputs& in);

  uint32_t burnerStarts() const { return burner_.starts(); }
  uint32_t burnerRunSeconds(Seconds now) const { return burner_.runSeconds(now); }

  // Een vergrendelde storing wissen, nadat de oorzaak is nagekeken.
  void resetFaults() {
    noRise_ = false;
    riseWatch_ = false;
    mismatch_ = false;
    mismatchWatch_ = false;
  }
  bool latched() const { return noRise_ || mismatch_; }

 private:
  struct Exercise {
    Seconds lastRun = 0;
    Seconds until = 0;
  };
  void exercise(const Settings& s, Seconds now, bool idle, bool& pump, Exercise& e);
  void stopAll(Seconds now);

  BurnerControl burner_;
  DhwControl dhw_;
  DemandSource demand_;

  bool summer_ = false;
  bool frost_ = false;
  bool overheat_ = false;
  bool chReleased_ = false;
  bool dhwPump_ = false;
  bool hadDemand_ = false;
  bool lastConsumerDhw_ = false;
  bool postRunActive_ = false;
  Seconds postRunUntil_ = 0;
  Exercise chExercise_;
  Exercise dhwExercise_;

  // Bewaking "brander aan, ketel warmt niet op".
  bool noRise_ = false;     // vergrendeld
  bool riseWatch_ = false;  // de brander brandt zonder pomp: de ketel moet nu opwarmen
  Seconds riseSince_ = 0;
  Seconds riseAt_ = 0;
  float riseAvg_ = 0.0f;
  float riseMin_ = 0.0f;

  // Bewaking "ketelsensor veel kouder dan de aanvoer".
  bool mismatch_ = false;       // vergrendeld
  bool mismatchWatch_ = false;  // het verschil is er nu
  Seconds mismatchSince_ = 0;
};

}  // namespace control
