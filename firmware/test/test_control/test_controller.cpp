#include <unity.h>

#include "Controller.h"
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

void run_controller_tests() {
  RUN_TEST(test_sanitize_limits_settings);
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
