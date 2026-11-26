#pragma once
#include "Controller.h"

namespace control {

namespace detail {
inline float lim(float v, float lo, float hi, float def) {
  if (std::isnan(v)) return def;
  return clampf(v, lo, hi);
}
inline Seconds lim(Seconds v, Seconds lo, Seconds hi) { return v < lo ? lo : (v > hi ? hi : v); }
}  // namespace detail

// Houdt alle instellingen binnen veilige grenzen, wat de interface ook doorstuurt.
inline void sanitize(Settings& s) {
  using detail::lim;
  const Settings d;

  CurveSettings& c = s.curve;
  c.minTarget = lim(c.minTarget, 40.0f, 70.0f, d.curve.minTarget);
  c.maxTarget = lim(c.maxTarget, c.minTarget, 85.0f, d.curve.maxTarget);
  c.outdoorCold = lim(c.outdoorCold, -30.0f, 10.0f, d.curve.outdoorCold);
  c.outdoorWarm = lim(c.outdoorWarm, c.outdoorCold + 1.0f, 30.0f, d.curve.outdoorWarm);
  c.targetCold = lim(c.targetCold, 30.0f, 90.0f, d.curve.targetCold);
  c.targetWarm = lim(c.targetWarm, 20.0f, 90.0f, d.curve.targetWarm);
  c.shift = lim(c.shift, -15.0f, 15.0f, 0.0f);
  if ((uint8_t)c.type > (uint8_t)CurveType::NonLinear) c.type = CurveType::Manual;
  c.slope = lim(c.slope, 0.2f, 3.5f, d.curve.slope);
  c.level = lim(c.level, 15.0f, 60.0f, d.curve.level);
  c.heatLimit = lim(c.heatLimit, 10.0f, 25.0f, d.curve.heatLimit);
  c.designOutdoor = lim(c.designOutdoor, -30.0f, c.heatLimit - 10.0f, d.curve.designOutdoor);
  c.exponent = lim(c.exponent, 1.0f, 2.0f, d.curve.exponent);

  BurnerSettings& b = s.burner;
  b.hysteresis = lim(b.hysteresis, 2.0f, 20.0f, d.burner.hysteresis);
  b.maxOvershoot = lim(b.maxOvershoot, 1.0f, 10.0f, d.burner.maxOvershoot);
  b.maxTemp = lim(b.maxTemp, 60.0f, 88.0f, d.burner.maxTemp);
  b.minOn = lim(b.minOn, 30, 600);
  b.minOff = lim(b.minOff, 30, 900);

  DhwSettings& w = s.dhw;
  w.setpoint = lim(w.setpoint, 40.0f, 65.0f, d.dhw.setpoint);
  w.ecoSetpoint = lim(w.ecoSetpoint, 10.0f, w.setpoint, d.dhw.ecoSetpoint);
  w.hysteresis = lim(w.hysteresis, 2.0f, 20.0f, d.dhw.hysteresis);
  w.boilerBoost = lim(w.boilerBoost, 5.0f, 25.0f, d.dhw.boilerBoost);
  w.maxChargeTime = lim(w.maxChargeTime, 600, 7200);
  w.lockoutAfterTimeout = lim(w.lockoutAfterTimeout, 300, 7200);
  w.legionellaTemp = lim(w.legionellaTemp, 60.0f, 70.0f, d.dhw.legionellaTemp);
  w.pumpOnDelta = lim(w.pumpOnDelta, 2.0f, 15.0f, d.dhw.pumpOnDelta);
  w.pumpOffDelta = lim(w.pumpOffDelta, 0.0f, w.pumpOnDelta - 1.0f, d.dhw.pumpOffDelta);
  w.maxTemp = lim(w.maxTemp, 60.0f, 75.0f, d.dhw.maxTemp);

  DemandSettings& m = s.demand;
  m.haTimeout = lim(m.haTimeout, 60, 3600);
  m.comfortTemp = lim(m.comfortTemp, 10.0f, 26.0f, d.demand.comfortTemp);
  m.ecoTemp = lim(m.ecoTemp, 5.0f, m.comfortTemp, d.demand.ecoTemp);
  m.roomHysteresis = lim(m.roomHysteresis, 0.1f, 2.0f, d.demand.roomHysteresis);

  s.summerOutdoorTemp = lim(s.summerOutdoorTemp, 10.0f, 30.0f, d.summerOutdoorTemp);
  s.summerHysteresis = lim(s.summerHysteresis, 0.5f, 5.0f, d.summerHysteresis);
  s.outdoorFallback = lim(s.outdoorFallback, -20.0f, 15.0f, d.outdoorFallback);
  s.chPumpReleaseTemp = lim(s.chPumpReleaseTemp, 30.0f, 60.0f, d.chPumpReleaseTemp);
  s.chPumpReleaseHyst = lim(s.chPumpReleaseHyst, 2.0f, 15.0f, d.chPumpReleaseHyst);
  s.postRun = lim(s.postRun, 0, 1800);
  s.frostBoilerTemp = lim(s.frostBoilerTemp, 3.0f, 10.0f, d.frostBoilerTemp);
  s.frostRoomTemp = lim(s.frostRoomTemp, 3.0f, 10.0f, d.frostRoomTemp);
  s.overheatTemp = lim(s.overheatTemp, b.maxTemp + 3.0f, 95.0f, d.overheatTemp);

  TankSettings& t = s.tank;
  t.capacityLiters = lim(t.capacityLiters, 100.0f, 20000.0f, d.tank.capacityLiters);
  t.heightCm = lim(t.heightCm, 20.0f, 500.0f, d.tank.heightCm);
  t.sensorOffsetCm = lim(t.sensorOffsetCm, 0.0f, 100.0f, 0.0f);
  t.lowWarningPct = lim(t.lowWarningPct, 0.0f, 50.0f, d.tank.lowWarningPct);
  t.probeRangeCm = lim(t.probeRangeCm, 50.0f, 1000.0f, d.tank.probeRangeCm);
  t.probeOffsetCm = lim(t.probeOffsetCm, 0.0f, 50.0f, 0.0f);
  t.fuelDensity = lim(t.fuelDensity, 0.7f, 1.1f, d.tank.fuelDensity);
  if ((uint8_t)t.shape > (uint8_t)TankShape::Table) t.shape = TankShape::Rectangular;

  // Peiltabel: binnen de tank houden, sorteren op hoogte, dubbele hoogtes weg,
  // en de inhoud mag met de hoogte nooit dalen.
  if (t.tableCount > TankSettings::kMaxPoints) t.tableCount = TankSettings::kMaxPoints;
  for (uint8_t i = 0; i < t.tableCount; i++) {
    t.table[i].cm = lim(t.table[i].cm, 0.0f, t.heightCm, 0.0f);
    t.table[i].liters = lim(t.table[i].liters, 0.0f, t.capacityLiters, 0.0f);
  }
  for (uint8_t i = 1; i < t.tableCount; i++) {
    TankPoint p = t.table[i];
    int8_t j = (int8_t)i - 1;
    while (j >= 0 && t.table[j].cm > p.cm) {
      t.table[j + 1] = t.table[j];
      j--;
    }
    t.table[j + 1] = p;
  }
  uint8_t kept = 0;
  for (uint8_t i = 0; i < t.tableCount; i++) {
    if (kept > 0 && t.table[i].cm - t.table[kept - 1].cm < 0.5f) continue;
    TankPoint p = t.table[i];
    if (kept > 0 && p.liters < t.table[kept - 1].liters) p.liters = t.table[kept - 1].liters;
    t.table[kept++] = p;
  }
  t.tableCount = kept;
}

}  // namespace control
