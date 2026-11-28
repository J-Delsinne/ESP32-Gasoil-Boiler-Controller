#include <unity.h>

#include "Controller.h"
#include "Presets.h"
#include "Sanitize.h"
#include "tests.h"

using namespace control;

// Rusttoestand: ketel lauw, buffervat warm genoeg, 5 graden buiten, geen CV-vraag.
static Inputs idleInputs(Seconds now) {
  Inputs in;
  in.now = now;
  in.boilerTemp = 30.0f;
  in.dhwTemp = 50.0f;
  in.outdoorTemp = 4.0f;
  return in;
}

// Het probleem van de oude installatie: sanitair moet laden zonder CV-vraag.
static void test_dhw_charges_without_heating_demand() {
  Settings s;
  Controller c;
  Inputs in = idleInputs(0);
  in.dhwTemp = 40.0f;
  Outputs o = c.update(s, in);
  TEST_ASSERT_TRUE(o.burner);
  TEST_ASSERT_TRUE(o.state == State::DhwCharge);
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 70.0f, o.boilerTarget);
  TEST_ASSERT_FALSE(o.dhwPump);  // ketel is nog kouder dan het vat
  TEST_ASSERT_FALSE(o.chPump);

  in.now = 60;
  in.boilerTemp = 50.0f;
  o = c.update(s, in);
  TEST_ASSERT_TRUE(o.dhwPump);
  TEST_ASSERT_FALSE(o.chPump);
}

static void test_heating_follows_curve_and_pump_release() {
  Settings s;
  Controller c;
  Inputs in = idleInputs(0);
  in.boilerTemp = 40.0f;
  in.demand.thermostatContact = true;
  Outputs o = c.update(s, in);
  TEST_ASSERT_TRUE(o.state == State::Heating);
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 57.5f, o.boilerTarget);
  TEST_ASSERT_TRUE(o.burner);
  TEST_ASSERT_FALSE(o.chPump);  // ketel eerst op temperatuur laten komen

  in.now = 60;
  in.boilerTemp = 46.0f;
  o = c.update(s, in);
  TEST_ASSERT_TRUE(o.chPump);
  TEST_ASSERT_FALSE(o.dhwPump);
}

static void test_dhw_priority() {
  Settings s;
  Controller c;
  Inputs in = idleInputs(0);
  in.boilerTemp = 60.0f;
  in.dhwTemp = 40.0f;
  in.demand.thermostatContact = true;
  Outputs o = c.update(s, in);
  TEST_ASSERT_TRUE(o.dhwPump);
  TEST_ASSERT_FALSE(o.chPump);
  TEST_ASSERT_TRUE(o.state == State::DhwCharge);

  Settings parallel;
  parallel.dhw.priority = false;
  Controller c2;
  o = c2.update(parallel, in);
  TEST_ASSERT_TRUE(o.dhwPump);
  TEST_ASSERT_TRUE(o.chPump);
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 70.0f, o.boilerTarget);
}

static void test_boiler_sensor_fault_stops_burner() {
  Settings s;
  Controller c;
  Inputs in = idleInputs(0);
  in.demand.thermostatContact = true;
  TEST_ASSERT_TRUE(c.update(s, in).burner);
  in.now = 10;
  in.boilerTemp = NAN;
  Outputs o = c.update(s, in);
  TEST_ASSERT_FALSE(o.burner);
  TEST_ASSERT_FALSE(o.chPump);
  TEST_ASSERT_TRUE(o.state == State::Fault);
  TEST_ASSERT_TRUE(o.faults & FaultBoilerSensor);
}

static void test_manual_switch_releases_everything() {
  Settings s;
  Controller c;
  Inputs in = idleInputs(0);
  in.boilerTemp = 60.0f;
  in.dhwTemp = 40.0f;
  in.demand.thermostatContact = true;
  c.update(s, in);
  in.now = 5;
  in.autoSwitch = false;
  Outputs o = c.update(s, in);
  TEST_ASSERT_FALSE(o.burner);
  TEST_ASSERT_FALSE(o.chPump);
  TEST_ASSERT_FALSE(o.dhwPump);
  TEST_ASSERT_TRUE(o.state == State::Manual);
}

static void test_summer_mode_with_hysteresis() {
  Settings s;
  Controller c;
  Inputs in = idleInputs(0);
  in.demand.thermostatContact = true;
  in.outdoorTemp = 20.0f;
  Outputs o = c.update(s, in);
  TEST_ASSERT_TRUE(o.summer);
  TEST_ASSERT_FALSE(o.burner);
  TEST_ASSERT_TRUE(o.state == State::Standby);

  in.now = 10;
  in.outdoorTemp = 17.5f;
  TEST_ASSERT_TRUE(c.update(s, in).summer);
  in.now = 20;
  in.outdoorTemp = 17.0f;
  o = c.update(s, in);
  TEST_ASSERT_FALSE(o.summer);
  TEST_ASSERT_TRUE(o.state == State::Heating);
}

static void test_mode_off_keeps_frost_protection() {
  Settings s;
  s.mode = Mode::Off;
  Controller c;
  Inputs in = idleInputs(0);
  in.dhwTemp = 20.0f;
  in.demand.thermostatContact = true;
  Outputs o = c.update(s, in);
  TEST_ASSERT_FALSE(o.burner);
  TEST_ASSERT_TRUE(o.state == State::Off);

  in.now = 10;
  in.boilerTemp = 5.0f;
  o = c.update(s, in);
  TEST_ASSERT_TRUE(o.burner);
  TEST_ASSERT_TRUE(o.chPump);
  TEST_ASSERT_TRUE(o.state == State::Frost);
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 55.0f, o.boilerTarget);
}

static void test_dhw_only_mode_ignores_heating_demand() {
  Settings s;
  s.mode = Mode::DhwOnly;
  Controller c;
  Inputs in = idleInputs(0);
  in.demand.thermostatContact = true;
  Outputs o = c.update(s, in);
  TEST_ASSERT_FALSE(o.burner);
  TEST_ASSERT_TRUE(o.state == State::Standby);
}

static void test_overheat_dumps_heat() {
  Settings s;
  Controller c;
  Inputs in = idleInputs(0);
  in.boilerTemp = 91.0f;
  Outputs o = c.update(s, in);
  TEST_ASSERT_FALSE(o.burner);
  TEST_ASSERT_TRUE(o.chPump);
  TEST_ASSERT_TRUE(o.dhwPump);
  TEST_ASSERT_TRUE(o.faults & FaultOverheat);
  TEST_ASSERT_TRUE(o.state == State::Fault);
}

static void test_outdoor_sensor_fault_uses_fallback() {
  Settings s;
  Controller c;
  Inputs in = idleInputs(0);
  in.outdoorTemp = NAN;
  in.demand.thermostatContact = true;
  Outputs o = c.update(s, in);
  TEST_ASSERT_TRUE(o.faults & FaultOutdoorSensor);
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 62.5f, o.boilerTarget);  // stooklijn bij 0 graden
  TEST_ASSERT_TRUE(o.burner);
}

static void test_post_run_after_heating() {
  Settings s;
  Controller c;
  Inputs in = idleInputs(0);
  in.boilerTemp = 70.0f;
  in.demand.thermostatContact = true;
  Outputs o = c.update(s, in);
  TEST_ASSERT_TRUE(o.chPump);

  in.now = 10;
  in.demand.thermostatContact = false;
  o = c.update(s, in);
  TEST_ASSERT_TRUE(o.state == State::PostRun);
  TEST_ASSERT_TRUE(o.chPump);

  in.now = 10 + 300;
  o = c.update(s, in);
  TEST_ASSERT_TRUE(o.state == State::Standby);
  TEST_ASSERT_FALSE(o.chPump);
}

static void test_post_run_after_dhw_goes_to_tank() {
  Settings s;
  s.mode = Mode::DhwOnly;
  Controller c;
  Inputs in = idleInputs(0);
  in.boilerTemp = 75.0f;
  in.dhwTemp = 40.0f;
  Outputs o = c.update(s, in);
  TEST_ASSERT_TRUE(o.dhwPump);

  in.now = 600;
  in.dhwTemp = 55.0f;
  o = c.update(s, in);
  TEST_ASSERT_TRUE(o.state == State::PostRun);
  TEST_ASSERT_TRUE(o.dhwPump);
  TEST_ASSERT_FALSE(o.chPump);
}

static void test_ha_fallback_is_reported() {
  Settings s;
  s.demand.mode = DemandMode::HomeAssistant;
  Controller c;
  Inputs in = idleInputs(0);
  in.demand.thermostatContact = true;
  Outputs o = c.update(s, in);
  TEST_ASSERT_TRUE(o.faults & FaultDemandFallback);
  TEST_ASSERT_TRUE(o.demandSource == ActiveSource::Thermostat);
  TEST_ASSERT_TRUE(o.state == State::Heating);
}

static void test_burner_lockout_is_reported() {
  Settings s;
  Controller c;
  Inputs in = idleInputs(0);
  in.burnerLockout = true;
  Outputs o = c.update(s, in);
  TEST_ASSERT_TRUE(o.faults & FaultBurnerLockout);
  TEST_ASSERT_TRUE(o.state == State::Fault);
}

static void test_pump_anti_seize() {
  Settings s;
  Controller c;
  Inputs in = idleInputs(100);
  Outputs o = c.update(s, in);
  TEST_ASSERT_FALSE(o.chPump);

  in.now = 7 * 86400;
  o = c.update(s, in);
  TEST_ASSERT_TRUE(o.chPump);
  TEST_ASSERT_TRUE(o.dhwPump);
  TEST_ASSERT_FALSE(o.burner);

  in.now += 60;
  o = c.update(s, in);
  TEST_ASSERT_FALSE(o.chPump);
  TEST_ASSERT_FALSE(o.dhwPump);
}

static void test_sanitize_limits_settings() {
  Settings s;
  s.burner.maxTemp = 200.0f;
  s.curve.minTarget = 10.0f;
  s.burner.hysteresis = NAN;
  s.burner.minOn = 0;
  s.overheatTemp = 50.0f;
  s.dhw.setpoint = 90.0f;
  sanitize(s);
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 88.0f, s.burner.maxTemp);
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 40.0f, s.curve.minTarget);
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 6.0f, s.burner.hysteresis);
  TEST_ASSERT_EQUAL_UINT32(30, s.burner.minOn);
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 91.0f, s.overheatTemp);
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 65.0f, s.dhw.setpoint);

  // Peiltabel: gesorteerd, dubbele hoogte weg, inhoud daalt nooit.
  Settings t;
  t.tank.heightCm = 180.0f;
  t.tank.table[0] = TankPoint{120.0f, 1250.0f};
  t.tank.table[1] = TankPoint{60.0f, 750.0f};
  t.tank.table[2] = TankPoint{60.2f, 760.0f};
  t.tank.table[3] = TankPoint{500.0f, 900.0f};
  t.tank.tableCount = 4;
  sanitize(t);
  TEST_ASSERT_EQUAL_UINT8(3, t.tank.tableCount);
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 60.0f, t.tank.table[0].cm);
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 120.0f, t.tank.table[1].cm);
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 180.0f, t.tank.table[2].cm);
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 1250.0f, t.tank.table[2].liters);

  // De standaardinstellingen blijven ongewijzigd.
  Settings d;
  sanitize(d);
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 85.0f, d.burner.maxTemp);
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 90.0f, d.overheatTemp);
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 55.0f, d.curve.minTarget);
}

// --- Uitleg voor de interface: de sturing zegt waarom ze doet wat ze doet. ---

static void test_explains_post_run_countdown() {
  Settings s;
  Controller c;
  Inputs in = idleInputs(0);
  in.boilerTemp = 70.0f;  // warm genoeg: de brander start niet
  in.demand.thermostatContact = true;
  Outputs o = c.update(s, in);
  TEST_ASSERT_EQUAL_UINT32(0, o.postRunLeft);

  in.now = 10;
  in.demand.thermostatContact = false;
  o = c.update(s, in);
  TEST_ASSERT_TRUE(o.state == State::PostRun);
  TEST_ASSERT_EQUAL_UINT32(300, o.postRunLeft);

  in.now = 110;
  o = c.update(s, in);
  TEST_ASSERT_EQUAL_UINT32(200, o.postRunLeft);

  in.now = 310;
  o = c.update(s, in);
  TEST_ASSERT_TRUE(o.state == State::Standby);
  TEST_ASSERT_EQUAL_UINT32(0, o.postRunLeft);
}

// Valt de vraag weg terwijl de brander pas gestart is, dan blijft hij aan tot zijn minimale looptijd om is.
static void test_explains_burner_minimum_run() {
  Settings s;
  Controller c;
  Inputs in = idleInputs(0);
  in.boilerTemp = 40.0f;
  in.demand.thermostatContact = true;
  Outputs o = c.update(s, in);
  TEST_ASSERT_TRUE(o.burner);
  TEST_ASSERT_EQUAL_UINT32(120, o.burnerMinOnLeft);

  in.now = 10;
  in.demand.thermostatContact = false;
  o = c.update(s, in);
  TEST_ASSERT_TRUE(o.burner);
  TEST_ASSERT_TRUE(o.state == State::PostRun);
  TEST_ASSERT_EQUAL_UINT32(110, o.burnerMinOnLeft);

  in.now = 120;
  o = c.update(s, in);
  TEST_ASSERT_FALSE(o.burner);
  TEST_ASSERT_EQUAL_UINT32(0, o.burnerMinOnLeft);
  TEST_ASSERT_TRUE(o.postRunLeft > 0);
}

static void test_explains_burner_rest_time() {
  Settings s;
  Controller c;
  Inputs in = idleInputs(0);
  in.boilerTemp = 40.0f;
  in.demand.thermostatContact = true;
  Outputs o = c.update(s, in);
  TEST_ASSERT_TRUE(o.burner);

  in.now = 130;
  in.boilerTemp = 60.0f;  // boven het doel van 57,5: brander uit
  o = c.update(s, in);
  TEST_ASSERT_FALSE(o.burner);
  TEST_ASSERT_EQUAL_UINT32(0, o.burnerRestLeft);  // warm genoeg: de rusttijd is niet de reden

  in.now = 140;
  in.boilerTemp = 45.0f;  // koud genoeg om te starten, maar de rusttijd van 180 s loopt nog
  o = c.update(s, in);
  TEST_ASSERT_FALSE(o.burner);
  TEST_ASSERT_EQUAL_UINT32(170, o.burnerRestLeft);

  in.now = 310;
  o = c.update(s, in);
  TEST_ASSERT_TRUE(o.burner);
  TEST_ASSERT_EQUAL_UINT32(0, o.burnerRestLeft);
}

static void test_explains_why_heating_is_blocked() {
  Inputs in = idleInputs(0);
  in.boilerTemp = 40.0f;
  in.demand.thermostatContact = true;

  Settings off;
  off.mode = Mode::Off;
  Controller c1;
  Outputs o = c1.update(off, in);
  TEST_ASSERT_TRUE(o.chRequest);
  TEST_ASSERT_TRUE(o.chBlock == ChBlock::ModeOff);
  TEST_ASSERT_FALSE(o.burner);

  Settings dhwOnly;
  dhwOnly.mode = Mode::DhwOnly;
  Controller c2;
  o = c2.update(dhwOnly, in);
  TEST_ASSERT_TRUE(o.chBlock == ChBlock::DhwOnly);

  Settings s;
  Controller c3;
  Inputs warm = in;
  warm.outdoorTemp = 20.0f;
  o = c3.update(s, warm);
  TEST_ASSERT_TRUE(o.chRequest);
  TEST_ASSERT_TRUE(o.chBlock == ChBlock::Summer);
  TEST_ASSERT_FALSE(o.state == State::Heating);

  Controller c4;
  Inputs tank = in;
  tank.dhwTemp = 40.0f;  // het buffervat laadt en heeft standaard voorrang
  o = c4.update(s, tank);
  TEST_ASSERT_TRUE(o.chBlock == ChBlock::DhwPriority);
  TEST_ASSERT_FALSE(o.chPump);

  Controller c5;
  o = c5.update(s, in);
  TEST_ASSERT_TRUE(o.chBlock == ChBlock::None);
  TEST_ASSERT_TRUE(o.state == State::Heating);
  TEST_ASSERT_TRUE(o.chPumpWaiting);  // ketel nog onder de vrijgavetemperatuur van 45 graden
  in.now = 60;
  in.boilerTemp = 50.0f;
  o = c5.update(s, in);
  TEST_ASSERT_FALSE(o.chPumpWaiting);
  TEST_ASSERT_TRUE(o.chPump);

  Controller c6;
  Inputs none = idleInputs(0);
  o = c6.update(s, none);
  TEST_ASSERT_FALSE(o.chRequest);
  TEST_ASSERT_TRUE(o.chBlock == ChBlock::None);
}

static void test_explains_dhw_reason() {
  Settings s;
  Controller c;
  Inputs in = idleInputs(0);
  Outputs o = c.update(s, in);
  TEST_ASSERT_FALSE(o.dhwCharging);
  TEST_ASSERT_TRUE(o.dhwReason == DhwReason::Comfort);
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 55.0f, o.dhwSetpoint);

  in.now = 10;
  in.dhwTemp = 40.0f;
  o = c.update(s, in);
  TEST_ASSERT_TRUE(o.dhwCharging);

  Controller eco;
  Inputs night = idleInputs(0);
  night.dhwScheduleActive = false;
  o = eco.update(s, night);
  TEST_ASSERT_TRUE(o.dhwReason == DhwReason::Eco);
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 40.0f, o.dhwSetpoint);
  TEST_ASSERT_FALSE(o.dhwCharging);

  Controller legio;
  Inputs window = idleInputs(0);
  window.legionellaWindow = true;
  o = legio.update(s, window);
  TEST_ASSERT_TRUE(o.dhwReason == DhwReason::Legionella);
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 62.0f, o.dhwSetpoint);
  TEST_ASSERT_TRUE(o.dhwCharging);

  Settings disabled;
  disabled.dhw.enabled = false;
  Controller none;
  o = none.update(disabled, in);
  TEST_ASSERT_TRUE(o.dhwReason == DhwReason::None);
  TEST_ASSERT_TRUE(std::isnan(o.dhwSetpoint));
  TEST_ASSERT_FALSE(o.dhwCharging);
}

// --- Fabrieksinstellingen ---

// De fabriekswaarden liggen binnen de toegelaten grenzen: sanitize verandert er niets aan.
static void test_factory_preset_is_within_limits() {
  const Settings f = factorySettings();
  Settings s = f;
  sanitize(s);
  TEST_ASSERT_TRUE(s.curve.type == CurveType::NonLinear);
  TEST_ASSERT_FLOAT_WITHIN(0.001f, f.curve.slope, s.curve.slope);
  TEST_ASSERT_FLOAT_WITHIN(0.001f, f.curve.level, s.curve.level);
  TEST_ASSERT_FLOAT_WITHIN(0.001f, f.curve.minTarget, s.curve.minTarget);
  TEST_ASSERT_FLOAT_WITHIN(0.001f, f.curve.maxTarget, s.curve.maxTarget);
  TEST_ASSERT_FLOAT_WITHIN(0.001f, f.burner.hysteresis, s.burner.hysteresis);
  TEST_ASSERT_EQUAL_UINT32(f.burner.minOn, s.burner.minOn);
  TEST_ASSERT_EQUAL_UINT32(f.burner.minOff, s.burner.minOff);
  TEST_ASSERT_FLOAT_WITHIN(0.001f, f.dhw.setpoint, s.dhw.setpoint);
  TEST_ASSERT_FLOAT_WITHIN(0.001f, f.dhw.legionellaTemp, s.dhw.legionellaTemp);
  TEST_ASSERT_FLOAT_WITHIN(0.001f, f.chPumpReleaseTemp, s.chPumpReleaseTemp);
  TEST_ASSERT_FLOAT_WITHIN(0.001f, f.summerOutdoorTemp, s.summerOutdoorTemp);
  TEST_ASSERT_FLOAT_WITHIN(0.001f, f.overheatTemp, s.overheatTemp);
}

// De keuzes van de preset, als getallen die je kunt narekenen.
static void test_factory_preset_suits_an_oil_boiler() {
  const Settings f = factorySettings();

  // Stooklijn voor radiatoren in een matig geïsoleerde woning.
  TEST_ASSERT_FLOAT_WITHIN(0.1f, 74.8f, curveTarget(f.curve, -10.0f));
  TEST_ASSERT_FLOAT_WITHIN(0.3f, 61.9f, curveTarget(f.curve, 0.0f));
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 60.0f, curveTarget(f.curve, 10.0f));  // ondergrens van de ketel
  TEST_ASSERT_TRUE(curveTarget(f.curve, -5.0f) > curveTarget(f.curve, 0.0f));

  // De ketel pendelt boven het dauwpunt van de rookgassen (45 tot 50 graden).
  TEST_ASSERT_TRUE(f.curve.minTarget - f.burner.hysteresis >= 50.0f);
  // Hoogstens 6 branderstarts per uur.
  TEST_ASSERT_TRUE(3600 / (f.burner.minOn + f.burner.minOff) <= 6);
  // De CV-pomp start pas boven dat dauwpunt, en onder de laagste keteltemperatuur.
  TEST_ASSERT_TRUE(f.chPumpReleaseTemp >= 50.0f);
  TEST_ASSERT_TRUE(f.chPumpReleaseTemp < f.curve.minTarget);
  // Ook de legionellacyclus blijft onder de maximale keteltemperatuur.
  TEST_ASSERT_TRUE(f.dhw.legionellaTemp + f.dhw.boilerBoost <= f.burner.maxTemp);
  TEST_ASSERT_FALSE(f.dhw.priority);  // verwarming en warm water tegelijk
}

// Een woning in de winter: met de fabrieksinstellingen wordt er verwarmd en warm water gemaakt, tegelijk.
static void test_factory_preset_heats_house_and_tank_together() {
  const Settings f = factorySettings();
  Controller c;
  Inputs in = idleInputs(0);
  in.boilerTemp = 65.0f;
  in.dhwTemp = 40.0f;
  in.outdoorTemp = -2.0f;
  in.demand.thermostatContact = true;
  Outputs o = c.update(f, in);
  TEST_ASSERT_TRUE(o.dhwPump);
  TEST_ASSERT_TRUE(o.chPump);
  TEST_ASSERT_TRUE(o.chBlock == ChBlock::None);
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 70.0f, o.boilerTarget);  // de hoogste van warm water (55 + 15) en stooklijn
}

static void test_reset_regulation_keeps_the_installation() {
  Settings s = factorySettings();
  s.tank.capacityLiters = 1234.0f;
  s.tank.heightCm = 150.0f;
  s.demand.mode = DemandMode::HomeAssistant;
  s.demand.fallback = FallbackMode::Off;
  s.curve.type = CurveType::Manual;
  s.curve.minTarget = 45.0f;
  s.burner.hysteresis = 3.0f;
  s.dhw.priority = true;
  s.summerOutdoorTemp = 24.0f;

  resetRegulation(s);
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 1234.0f, s.tank.capacityLiters);
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 150.0f, s.tank.heightCm);
  TEST_ASSERT_TRUE(s.demand.mode == DemandMode::HomeAssistant);
  TEST_ASSERT_TRUE(s.demand.fallback == FallbackMode::Off);
  TEST_ASSERT_TRUE(s.curve.type == CurveType::NonLinear);
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 60.0f, s.curve.minTarget);
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 8.0f, s.burner.hysteresis);
  TEST_ASSERT_FALSE(s.dhw.priority);
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 18.0f, s.summerOutdoorTemp);
}

void run_controller_tests() {
  RUN_TEST(test_sanitize_limits_settings);
  RUN_TEST(test_factory_preset_is_within_limits);
  RUN_TEST(test_factory_preset_suits_an_oil_boiler);
  RUN_TEST(test_factory_preset_heats_house_and_tank_together);
  RUN_TEST(test_reset_regulation_keeps_the_installation);
  RUN_TEST(test_explains_post_run_countdown);
  RUN_TEST(test_explains_burner_minimum_run);
  RUN_TEST(test_explains_burner_rest_time);
  RUN_TEST(test_explains_why_heating_is_blocked);
  RUN_TEST(test_explains_dhw_reason);
  RUN_TEST(test_dhw_charges_without_heating_demand);
  RUN_TEST(test_heating_follows_curve_and_pump_release);
  RUN_TEST(test_dhw_priority);
  RUN_TEST(test_boiler_sensor_fault_stops_burner);
  RUN_TEST(test_manual_switch_releases_everything);
  RUN_TEST(test_summer_mode_with_hysteresis);
  RUN_TEST(test_mode_off_keeps_frost_protection);
  RUN_TEST(test_dhw_only_mode_ignores_heating_demand);
  RUN_TEST(test_overheat_dumps_heat);
  RUN_TEST(test_outdoor_sensor_fault_uses_fallback);
  RUN_TEST(test_post_run_after_heating);
  RUN_TEST(test_post_run_after_dhw_goes_to_tank);
  RUN_TEST(test_ha_fallback_is_reported);
  RUN_TEST(test_burner_lockout_is_reported);
  RUN_TEST(test_pump_anti_seize);
}
