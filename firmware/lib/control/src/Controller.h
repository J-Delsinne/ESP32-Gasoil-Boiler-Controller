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
};

struct Settings {
  Mode mode = Mode::Auto;
  CurveSettings curve;
  BurnerSettings burner;
  DhwSettings dhw;
  DemandSettings demand;
  TankSettings tank;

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
};

class Controller {
 public:
  Outputs update(const Settings& s, const Inputs& in);

  uint32_t burnerStarts() const { return burner_.starts(); }
  uint32_t burnerRunSeconds(Seconds now) const { return burner_.runSeconds(now); }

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
};

}  // namespace control
