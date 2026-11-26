#include <unity.h>

#include "Controller.h"
#include "PlantSim.h"
#include "tests.h"

using namespace control;

// Het thermisch model staat in lib/control (PlantSim.h); de firmware gebruikt
// hetzelfde model voor haar simulatiemodus.
struct Plant : PlantSim {
  Inputs inputs(Seconds now) const {
    Inputs in;
    in.now = now;
    in.boilerTemp = boiler;
    in.dhwTemp = dhw;
    in.outdoorTemp = outdoor;
    in.demand.roomTemp = room;
    return in;
  }
};

static void test_sim_summer_dhw_only() {
  Settings s;
  s.mode = Mode::DhwOnly;
  Controller c;
  Plant p;
  p.dhw = 40.0f;
  float maxBoiler = 0.0f;
  bool timedOut = false;
  Seconds reachedAt = 0;
  for (Seconds t = 0; t < 2 * 3600; t++) {
    Outputs o = c.update(s, p.inputs(t));
    TEST_ASSERT_FALSE(o.chPump);
    if (o.dhwPump) TEST_ASSERT_TRUE(p.boiler > p.dhw);
    if (o.faults & FaultDhwTimeout) timedOut = true;
    p.step(o, 1.0f);
    if (p.boiler > maxBoiler) maxBoiler = p.boiler;
    if (reachedAt == 0 && p.dhw >= 55.0f) reachedAt = t;
  }
  TEST_ASSERT_TRUE(reachedAt > 0);
  TEST_ASSERT_TRUE(reachedAt < 45 * 60);
  TEST_ASSERT_FALSE(timedOut);
  TEST_ASSERT_TRUE(maxBoiler < 90.0f);
}

static void test_sim_winter_day() {
  Settings s;
  s.demand.mode = DemandMode::RoomSensor;
  Controller c;
  Plant p;
  p.room = 17.0f;
  p.outdoor = 0.0f;
  float maxBoiler = 0.0f;
  float minDhw = 100.0f;
  uint16_t faults = 0;
  const Seconds day = 24 * 3600;
  for (Seconds t = 0; t < day; t++) {
    // Elke 4 uur 10 minuten warm water tappen.
    p.tapKw = (t % (4 * 3600)) < 600 ? 2.0f : 0.0f;
    Outputs o = c.update(s, p.inputs(t));
    if (o.chPump) TEST_ASSERT_TRUE(p.boiler > 39.9f);       // ketelbescherming
    if (o.dhwPump) TEST_ASSERT_TRUE(p.boiler > p.dhw);      // nooit het vat afkoelen
    faults |= o.faults;
    p.step(o, 1.0f);
    if (p.boiler > maxBoiler) maxBoiler = p.boiler;
    if (t > 3600 && p.dhw < minDhw) minDhw = p.dhw;
  }
  TEST_ASSERT_EQUAL_UINT16(0, faults);
  TEST_ASSERT_TRUE(maxBoiler < 90.0f);
  TEST_ASSERT_TRUE(minDhw > 45.0f);
  TEST_ASSERT_FLOAT_WITHIN(1.0f, 20.5f, p.room);
  // Anti-pendel: gemiddeld minder dan 8 branderstarts per uur.
  TEST_ASSERT_TRUE(c.burnerStarts() > 0);
  TEST_ASSERT_TRUE(c.burnerStarts() < 24 * 8);
  TEST_MESSAGE("winterdag gesimuleerd");
}

static void test_sim_sensor_failure_mid_run() {
  Settings s;
  Controller c;
  Plant p;
  p.dhw = 40.0f;
  for (Seconds t = 0; t < 3600; t++) {
    Inputs in = p.inputs(t);
    in.demand.thermostatContact = true;
    if (t >= 1000) in.boilerTemp = NAN;
    Outputs o = c.update(s, in);
    if (t >= 1000) {
      TEST_ASSERT_FALSE(o.burner);
      TEST_ASSERT_TRUE(o.state == State::Fault);
    }
    p.step(o, 1.0f);
  }
}

void run_simulation_tests() {
  RUN_TEST(test_sim_summer_dhw_only);
  RUN_TEST(test_sim_winter_day);
  RUN_TEST(test_sim_sensor_failure_mid_run);
}
