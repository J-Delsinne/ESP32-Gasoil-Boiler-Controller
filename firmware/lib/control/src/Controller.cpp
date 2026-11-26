#include "Controller.h"

namespace control {

void Controller::stopAll(Seconds now) {
  burner_.forceOff(now);
  dhw_.reset();
  dhwPump_ = false;
  chReleased_ = false;
  hadDemand_ = false;
  postRunActive_ = false;
}

// Laat een pomp kort draaien als ze lang heeft stilgestaan (tegen vastzitten).
void Controller::exercise(const Settings& s, Seconds now, bool idle, bool& pump, Exercise& e) {
  if (pump) {
    e.lastRun = now;
    e.until = 0;
    return;
  }
  if (e.until != 0) {
    if (now < e.until) {
      pump = true;
      return;
    }
    e.until = 0;
    e.lastRun = now;
  }
  if (idle && s.antiSeizeInterval > 0 && now - e.lastRun >= s.antiSeizeInterval) {
    e.until = now + s.antiSeizeRun;
    pump = true;
  }
}

Outputs Controller::update(const Settings& s, const Inputs& in) {
  Outputs out;
  const Seconds now = in.now;
  const bool boilerOk = validTemp(in.boilerTemp);
  const bool dhwOk = validTemp(in.dhwTemp);
  const bool outdoorOk = validTemp(in.outdoorTemp);
  const float outdoor = outdoorOk ? in.outdoorTemp : s.outdoorFallback;

  if (s.dhw.enabled && !dhwOk) out.faults |= FaultDhwSensor;
  if (!outdoorOk) out.faults |= FaultOutdoorSensor;
  if (in.burnerLockout) out.faults |= FaultBurnerLockout;

  // Schakelaar op Manueel: de oude thermostaten sturen, wij doen niets.
  if (!in.autoSwitch) {
    stopAll(now);
    out.state = State::Manual;
    return out;
  }

  // Zonder ketelsensor kunnen we niet veilig stoken.
  if (!boilerOk) {
    stopAll(now);
    out.faults |= FaultBoilerSensor;
    out.state = State::Fault;
    return out;
  }

  // Oververhitting: brander uit en warmte afvoeren via beide circuits.
  if (in.boilerTemp >= s.overheatTemp) overheat_ = true;
  else if (in.boilerTemp <= s.overheatTemp - 10.0f) overheat_ = false;
  if (overheat_) {
    stopAll(now);
    out.faults |= FaultOverheat;
    out.chPump = true;
    out.dhwPump = dhwOk && in.boilerTemp > in.dhwTemp;
    out.state = State::Fault;
    return out;
  }

  // Zomerstand met hysteresis.
  if (outdoor >= s.summerOutdoorTemp) summer_ = true;
  else if (outdoor <= s.summerOutdoorTemp - s.summerHysteresis) summer_ = false;
  out.summer = summer_;

  // CV-vraag.
  DemandResult d = demand_.update(s.demand, now, in.demand);
  out.demandSource = d.source;
  if (d.degraded) out.faults |= FaultDemandFallback;
  const bool chDemand = s.mode == Mode::Auto && !summer_ && d.demand;

  // Vorstbeveiliging (ook in stand Uit).
  const bool roomOk = validTemp(in.demand.roomTemp);
  if (in.boilerTemp <= s.frostBoilerTemp || (roomOk && in.demand.roomTemp <= s.frostRoomTemp)) {
    frost_ = true;
  } else if (in.boilerTemp > s.frostBoilerTemp + 5.0f &&
             (!roomOk || in.demand.roomTemp > s.frostRoomTemp + 1.0f)) {
    frost_ = false;
  }

  // Sanitair warm water: onafhankelijk van de CV-vraag.
  bool dhwCharge = false;
  if (s.mode == Mode::Off) {
    dhw_.reset();
  } else {
    dhwCharge = dhw_.update(s.dhw, now, in.dhwTemp, in.dhwScheduleActive, in.legionellaWindow);
    if (dhw_.lockedOut()) out.faults |= FaultDhwTimeout;
  }

  // Gewenste keteltemperatuur = hoogste van alle actieve vragen.
  const bool chActive = chDemand && !(dhwCharge && s.dhw.priority);
  float target = NAN;
  if (dhwCharge) target = dhw_.activeSetpoint() + s.dhw.boilerBoost;
  if (chActive) {
    float t = curveTarget(s.curve, outdoor);
    if (!validTemp(target) || t > target) target = t;
  }
  if (frost_ && !validTemp(target)) target = s.curve.minTarget;
  const bool anyDemand = validTemp(target);
  out.boilerTarget = target;
  out.burner = burner_.update(s.burner, now, in.boilerTemp, target);

  // Nadraai: restwarmte uit de ketel halen nadat de vraag wegvalt.
  if (anyDemand) {
    hadDemand_ = true;
    postRunActive_ = false;
    lastConsumerDhw_ = dhwCharge;
  } else {
    if (hadDemand_ || out.burner) {
      hadDemand_ = false;
      postRunActive_ = true;
      postRunUntil_ = now + s.postRun;
    }
    if (postRunActive_ && now >= postRunUntil_) postRunActive_ = false;
  }
  const bool postRun = postRunActive_;
  const bool chAllowed = s.mode == Mode::Auto && !summer_;
  const bool postRunToDhw = postRun && (lastConsumerDhw_ || !chAllowed) && dhwOk &&
                            s.dhw.enabled && s.mode != Mode::Off && in.dhwTemp < s.dhw.maxTemp;
  const bool postRunToCh = postRun && !postRunToDhw && !lastConsumerDhw_ && chAllowed;

  // Boilerpomp: alleen als de ketel warmer is dan het vat.
  if ((dhwCharge || postRunToDhw) && dhwOk) {
    if (in.boilerTemp >= in.dhwTemp + s.dhw.pumpOnDelta) dhwPump_ = true;
    else if (in.boilerTemp <= in.dhwTemp + s.dhw.pumpOffDelta) dhwPump_ = false;
  } else {
    dhwPump_ = false;
  }
  out.dhwPump = dhwPump_;

  // CV-pomp: pas vrij als de ketel op temperatuur is (ketelbescherming).
  if (in.boilerTemp >= s.chPumpReleaseTemp) chReleased_ = true;
  else if (in.boilerTemp <= s.chPumpReleaseTemp - s.chPumpReleaseHyst) chReleased_ = false;
  out.chPump = frost_ || ((chActive || postRunToCh) && chReleased_);

  const bool idle = !anyDemand && !postRun && !out.burner;
  exercise(s, now, idle, out.chPump, chExercise_);
  exercise(s, now, idle, out.dhwPump, dhwExercise_);

  if (in.burnerLockout) out.state = State::Fault;
  else if (dhwCharge) out.state = State::DhwCharge;
  else if (chActive) out.state = State::Heating;
  else if (frost_) out.state = State::Frost;
  else if (postRun || out.burner) out.state = State::PostRun;
  else if (s.mode == Mode::Off) out.state = State::Off;
  else out.state = State::Standby;
  return out;
}

}  // namespace control
