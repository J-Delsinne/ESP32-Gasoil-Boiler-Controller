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

  // Zonder betrouwbare ketelsensor kunnen we niet veilig stoken. Dat geldt ook in stand Uit:
  // de vorstbeveiliging mag niet starten op een meting die niet klopt.
  if (in.boilerUnstable) out.faults |= FaultBoilerUnstable;
  else if (!boilerOk) out.faults |= FaultBoilerSensor;

  // Kruiscontrole: het water in de aanvoer komt uit de ketel, dus de ketel kan niet veel kouder
  // zijn dan de aanvoer. Meet de ketelsensor dat toch, dan klopt hij niet (losgekomen, slecht
  // contact, verkeerde waarde). Zolang het verschil er is, blijft de brander uit; duurt het
  // een minuut, dan blijft hij vergrendeld tot iemand heeft nagekeken.
  if (boilerOk && validTemp(in.flowTemp) && in.flowTemp - in.boilerTemp >= s.safety.flowAboveBoiler) {
    if (!mismatchWatch_) {
      mismatchWatch_ = true;
      mismatchSince_ = now;
    }
    if (now - mismatchSince_ >= s.safety.flowAboveTime) mismatch_ = true;
  } else {
    mismatchWatch_ = false;
  }
  if (mismatch_ || mismatchWatch_) out.faults |= FaultBoilerMismatch;

  // Vergrendeld: de brander brandde zonder dat de ketel opwarmde. Eerst nakijken, dan wissen.
  if (noRise_) out.faults |= FaultNoHeatRise;

  // Oververhitting: brander uit en warmte afvoeren via beide circuits. De aanvoersensor telt mee
  // als tweede meting van het ketelwater, ook als de ketelsensor zelf niet te vertrouwen is.
  float hottest = boilerOk ? in.boilerTemp : NAN;
  if (validTemp(in.flowTemp) && (!validTemp(hottest) || in.flowTemp > hottest)) hottest = in.flowTemp;
  if (!validTemp(hottest)) overheat_ = false;
  else if (hottest >= s.overheatTemp) overheat_ = true;
  else if (hottest <= s.overheatTemp - 10.0f) overheat_ = false;
  if (overheat_) {
    stopAll(now);
    riseWatch_ = false;
    out.faults |= FaultOverheat;
    out.chPump = true;
    out.dhwPump = dhwOk && hottest > in.dhwTemp;
    out.state = State::Fault;
    return out;
  }

  // Een ketelsensor die ontbreekt of niet klopt, of een vergrendelde storing: alles uit.
  if (out.faults & (FaultBoilerSensor | FaultBoilerUnstable | FaultBoilerMismatch | FaultNoHeatRise)) {
    stopAll(now);
    riseWatch_ = false;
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
  out.chRequest = d.demand;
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
  out.dhwCharging = dhwCharge;
  out.dhwReason = dhw_.reason();
  if (out.dhwReason != DhwReason::None) out.dhwSetpoint = dhw_.activeSetpoint();

  // Uitleg: wat houdt de verwarming tegen, los van de vraag of er nu warmte gevraagd wordt.
  if (s.mode == Mode::Off) out.chBlock = ChBlock::ModeOff;
  else if (s.mode == Mode::DhwOnly) out.chBlock = ChBlock::DhwOnly;
  else if (summer_) out.chBlock = ChBlock::Summer;
  else if (dhwCharge && s.dhw.priority) out.chBlock = ChBlock::DhwPriority;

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
  out.burner = burner_.update(s.burner, now, in.boilerTemp, target, in.flowTemp);
  out.burnerMinOnLeft = burner_.minOnLeft(s.burner, now);
  if (anyDemand && !out.burner) {
    // Alleen melden als de ketel koud genoeg is om te starten: dan is de rusttijd de reden van het wachten.
    const float tgt = target < s.burner.maxTemp ? target : s.burner.maxTemp;
    if (in.boilerTemp <= tgt - s.burner.hysteresis) out.burnerRestLeft = burner_.restLeft(s.burner, now);
  }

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
  if (postRun && postRunUntil_ > now) out.postRunLeft = postRunUntil_ - now;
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
  out.chPumpWaiting = chActive && !chReleased_ && !frost_;

  const bool idle = !anyDemand && !postRun && !out.burner;
  exercise(s, now, idle, out.chPump, chExercise_);
  exercise(s, now, idle, out.dhwPump, dhwExercise_);

  // Bewaking: brandt de brander terwijl geen pomp draait, dan moet de ketel opwarmen. Doet hij
  // dat niet, dan meet de sensor de ketel niet (losgekomen, slecht contact) of brandt de brander
  // niet. In beide gevallen stoppen we en blijft de brander uit tot iemand heeft nagekeken.
  if (in.outputsLive && out.burner && !out.chPump && !out.dhwPump) {
    if (!riseWatch_) {
      riseWatch_ = true;
      riseSince_ = now;
      riseAt_ = now;
      riseAvg_ = in.boilerTemp;
      riseMin_ = in.boilerTemp;
    }
    // Traag gemiddelde: een meting die wat heen en weer gaat, telt niet als opwarmen.
    const float dt = (float)(now - riseAt_);
    riseAt_ = now;
    riseAvg_ += (in.boilerTemp - riseAvg_) * (dt >= s.safety.noRiseSmoothing ? 1.0f : dt / s.safety.noRiseSmoothing);
    if (riseAvg_ < riseMin_) riseMin_ = riseAvg_;
    if (riseAvg_ >= riseMin_ + s.safety.noRiseDelta) {
      // De ketel warmt op: vanaf dit niveau opnieuw kijken.
      riseSince_ = now;
      riseMin_ = riseAvg_;
    } else if (now - riseSince_ >= s.safety.noRiseTime) {
      noRise_ = true;
      riseWatch_ = false;
      stopAll(now);
      Outputs f;
      f.faults = out.faults | FaultNoHeatRise;
      f.state = State::Fault;
      f.summer = out.summer;
      f.demandSource = out.demandSource;
      return f;
    }
  } else {
    riseWatch_ = false;
  }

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
