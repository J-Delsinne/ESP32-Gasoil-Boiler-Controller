#include <unity.h>

#include "A02Parser.h"
#include "BurnerControl.h"
#include "DemandSource.h"
#include "DhwControl.h"
#include "HeatingCurve.h"
#include "Schedule.h"
#include "TankLevel.h"
#include "tests.h"

using namespace control;

// --- Stooklijn ---------------------------------------------------------------

static void test_curve_follows_line_and_limits() {
  CurveSettings s;
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 75.0f, curveTarget(s, -10.0f));
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 75.0f, curveTarget(s, -20.0f));
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 57.5f, curveTarget(s, 4.0f));
  // De lijn zou 40 geven, maar de minimale keteltemperatuur wint.
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 55.0f, curveTarget(s, 18.0f));
}

static void test_curve_shift_and_max() {
  CurveSettings s;
  s.shift = 5.0f;
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 62.5f, curveTarget(s, 4.0f));
  s.shift = 20.0f;
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 80.0f, curveTarget(s, -10.0f));
}

// Lineaire formule: T = level + slope * (stookgrens - buiten).
// Rekenvoorbeeld uit de bron (vloerverwarming): 22 + 0,48 * (15 - 0) = 29,2.
static void test_curve_linear_formula() {
  CurveSettings s;
  s.type = CurveType::Linear;
  s.level = 22.0f;
  s.slope = 0.48f;
  s.heatLimit = 15.0f;
  s.minTarget = 0.0f;
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 29.2f, curveTarget(s, 0.0f));
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 22.0f, curveTarget(s, 15.0f));

  // Met de standaardwaarden voor radiatoren: 30 + 1,6 * 28 = 74,8 bij -10.
  CurveSettings r;
  r.type = CurveType::Linear;
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 74.8f, curveTarget(r, -10.0f));
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 58.8f, curveTarget(r, 0.0f));
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 55.0f, curveTarget(r, 10.0f));   // ondergrens
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 80.0f, curveTarget(r, -25.0f));  // bovengrens
  r.shift = 3.0f;
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 61.8f, curveTarget(r, 0.0f));
}

// Niet-lineair: zelfde eindpunten als de lineaire vorm, daartussen warmer.
static void test_curve_nonlinear_formula() {
  CurveSettings lin;
  lin.type = CurveType::Linear;
  lin.minTarget = 0.0f;
  lin.maxTarget = 200.0f;
  CurveSettings non = lin;
  non.type = CurveType::NonLinear;

  TEST_ASSERT_FLOAT_WITHIN(0.01f, curveTarget(lin, -10.0f), curveTarget(non, -10.0f));  // ontwerppunt
  TEST_ASSERT_FLOAT_WITHIN(0.01f, curveTarget(lin, 18.0f), curveTarget(non, 18.0f));    // stookgrens
  TEST_ASSERT_TRUE(curveTarget(non, 4.0f) > curveTarget(lin, 4.0f) + 2.0f);

  // Halverwege: x = 0,5 -> 30 + 44,8 * 0,5^(1/1,3) = 56,29.
  TEST_ASSERT_FLOAT_WITHIN(0.05f, 56.29f, curveTarget(non, 4.0f));

  // Exponent 1 valt samen met de lineaire vorm.
  non.exponent = 1.0f;
  TEST_ASSERT_FLOAT_WITHIN(0.01f, curveTarget(lin, 4.0f), curveTarget(non, 4.0f));
  // Boven de stookgrens geen knik en geen ongeldige waarde.
  non.exponent = 1.3f;
  TEST_ASSERT_FALSE(std::isnan(curveTarget(non, 25.0f)));
  TEST_ASSERT_TRUE(curveTarget(non, 25.0f) < curveTarget(non, 18.0f));
}

// --- Brander -----------------------------------------------------------------

static void test_burner_hysteresis() {
  BurnerSettings s;
  BurnerControl b;
  TEST_ASSERT_FALSE(b.update(s, 0, 66.0f, 70.0f));  // binnen de hysteresis
  TEST_ASSERT_TRUE(b.update(s, 1, 64.0f, 70.0f));
  TEST_ASSERT_EQUAL_UINT32(1, b.starts());
}

static void test_burner_min_on_and_min_off() {
  BurnerSettings s;
  BurnerControl b;
  TEST_ASSERT_TRUE(b.update(s, 0, 50.0f, 70.0f));
  TEST_ASSERT_TRUE(b.update(s, 60, 70.0f, 70.0f));    // doel bereikt, maar minimale looptijd
  TEST_ASSERT_FALSE(b.update(s, 120, 70.0f, 70.0f));
  TEST_ASSERT_EQUAL_UINT32(120, b.runSeconds(200));
  TEST_ASSERT_FALSE(b.update(s, 130, 60.0f, 70.0f));  // minimale rusttijd
  TEST_ASSERT_TRUE(b.update(s, 300, 60.0f, 70.0f));
  TEST_ASSERT_EQUAL_UINT32(2, b.starts());
}

static void test_burner_overshoot_cuts_min_on() {
  BurnerSettings s;
  BurnerControl b;
  TEST_ASSERT_TRUE(b.update(s, 0, 50.0f, 70.0f));
  TEST_ASSERT_FALSE(b.update(s, 30, 75.0f, 70.0f));
}

static void test_burner_demand_removed() {
  BurnerSettings s;
  BurnerControl b;
  TEST_ASSERT_TRUE(b.update(s, 0, 50.0f, 70.0f));
  TEST_ASSERT_TRUE(b.update(s, 10, 52.0f, NAN));
  TEST_ASSERT_FALSE(b.update(s, 120, 60.0f, NAN));
}

static void test_burner_max_temp_and_bad_sensor() {
  BurnerSettings s;
  BurnerControl b;
  TEST_ASSERT_TRUE(b.update(s, 0, 78.0f, 95.0f));   // doel wordt begrensd op 85
  TEST_ASSERT_FALSE(b.update(s, 10, 85.0f, 95.0f));
  BurnerControl c;
  TEST_ASSERT_TRUE(c.update(s, 0, 50.0f, 70.0f));
  TEST_ASSERT_FALSE(c.update(s, 5, NAN, 70.0f));
}

// --- Sanitair ----------------------------------------------------------------

static void test_dhw_hysteresis() {
  DhwSettings s;
  DhwControl d;
  TEST_ASSERT_FALSE(d.update(s, 0, 50.0f, true, false));
  TEST_ASSERT_TRUE(d.update(s, 1, 48.0f, true, false));
  TEST_ASSERT_TRUE(d.update(s, 2, 54.0f, true, false));
  TEST_ASSERT_FALSE(d.update(s, 3, 55.0f, true, false));
}

static void test_dhw_eco_outside_schedule() {
  DhwSettings s;
  DhwControl d;
  TEST_ASSERT_FALSE(d.update(s, 0, 45.0f, false, false));
  TEST_ASSERT_TRUE(d.update(s, 1, 33.0f, false, false));
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 40.0f, d.activeSetpoint());
}

static void test_dhw_timeout_and_lockout() {
  DhwSettings s;
  DhwControl d;
  TEST_ASSERT_TRUE(d.update(s, 0, 40.0f, true, false));
  TEST_ASSERT_FALSE(d.update(s, 2700, 45.0f, true, false));
  TEST_ASSERT_TRUE(d.lockedOut());
  TEST_ASSERT_FALSE(d.update(s, 2800, 45.0f, true, false));
  TEST_ASSERT_TRUE(d.update(s, 4500, 45.0f, true, false));
  TEST_ASSERT_FALSE(d.lockedOut());
}

static void test_dhw_legionella_once_per_window() {
  DhwSettings s;
  DhwControl d;
  TEST_ASSERT_FALSE(d.update(s, 0, 56.0f, true, false));
  TEST_ASSERT_TRUE(d.update(s, 1, 56.0f, true, true));
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 62.0f, d.activeSetpoint());
  TEST_ASSERT_FALSE(d.update(s, 2, 62.0f, true, true));
  TEST_ASSERT_FALSE(d.update(s, 3, 56.0f, true, true));   // al gedaan in dit venster
  TEST_ASSERT_FALSE(d.update(s, 4, 56.0f, true, false));
  TEST_ASSERT_TRUE(d.update(s, 5, 56.0f, true, true));    // nieuw venster
}

static void test_dhw_disabled_or_bad_sensor() {
  DhwSettings s;
  DhwControl d;
  TEST_ASSERT_FALSE(d.update(s, 0, NAN, true, false));
  s.enabled = false;
  TEST_ASSERT_FALSE(d.update(s, 1, 20.0f, true, false));
}

// --- CV-vraagbron ------------------------------------------------------------

static void test_demand_thermostat() {
  DemandSettings s;
  DemandSource d;
  DemandInputs in;
  in.thermostatContact = true;
  DemandResult r = d.update(s, 0, in);
  TEST_ASSERT_TRUE(r.demand);
  TEST_ASSERT_FALSE(r.degraded);
  TEST_ASSERT_TRUE(r.source == ActiveSource::Thermostat);
}

static void test_demand_home_assistant_with_timeout() {
  DemandSettings s;
  s.mode = DemandMode::HomeAssistant;
  DemandSource d;
  DemandInputs in;
  DemandResult r = d.update(s, 50, in);  // nog nooit iets van HA gehoord
  TEST_ASSERT_TRUE(r.degraded);

  in.haSeen = true;
  in.haLastSeen = 100;
  in.haDemand = true;
  r = d.update(s, 200, in);
  TEST_ASSERT_TRUE(r.demand);
  TEST_ASSERT_TRUE(r.source == ActiveSource::HomeAssistant);
  TEST_ASSERT_FALSE(r.degraded);

  r = d.update(s, 700, in);  // HA is stil: terugval op de thermostaat
  TEST_ASSERT_TRUE(r.degraded);
  TEST_ASSERT_FALSE(r.demand);
  in.thermostatContact = true;
  r = d.update(s, 701, in);
  TEST_ASSERT_TRUE(r.demand);
  TEST_ASSERT_TRUE(r.source == ActiveSource::Thermostat);
}

static void test_demand_room_sensor() {
  DemandSettings s;
  s.mode = DemandMode::RoomSensor;
  DemandSource d;
  DemandInputs in;
  in.roomTemp = 20.3f;
  TEST_ASSERT_FALSE(d.update(s, 0, in).demand);
  in.roomTemp = 20.1f;
  TEST_ASSERT_TRUE(d.update(s, 1, in).demand);
  in.roomTemp = 20.4f;
  TEST_ASSERT_TRUE(d.update(s, 2, in).demand);
  in.roomTemp = 20.5f;
  TEST_ASSERT_FALSE(d.update(s, 3, in).demand);
  in.roomTemp = 18.0f;
  in.scheduleActive = false;  // eco = 17
  TEST_ASSERT_FALSE(d.update(s, 4, in).demand);
}

static void test_demand_room_sensor_fallbacks() {
  DemandSettings s;
  s.mode = DemandMode::RoomSensor;
  s.fallback = FallbackMode::AlwaysOn;
  DemandSource d;
  DemandInputs in;  // roomTemp = NAN
  DemandResult r = d.update(s, 0, in);
  TEST_ASSERT_TRUE(r.demand);
  TEST_ASSERT_TRUE(r.degraded);
  s.fallback = FallbackMode::Off;
  r = d.update(s, 1, in);
  TEST_ASSERT_FALSE(r.demand);
  TEST_ASSERT_TRUE(r.degraded);
}

// --- Tank --------------------------------------------------------------------

static void test_tank_rectangular() {
  TankSettings s;
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 0.5f, tankFillFraction(s, 75.0f));
  TEST_ASSERT_FLOAT_WITHIN(0.5f, 1000.0f, tankLiters(s, 75.0f));
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 1.0f, tankFillFraction(s, 500.0f));
}

static void test_tank_cylinder() {
  TankSettings s;
  s.shape = TankShape::HorizontalCylinder;
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 0.0f, tankFillFraction(s, 0.0f));
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 0.5f, tankFillFraction(s, 75.0f));
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 1.0f, tankFillFraction(s, 150.0f));
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 0.1955f, tankFillFraction(s, 37.5f));
}

static void test_tank_distance_and_consumption() {
  TankSettings s;
  s.sensorOffsetCm = 10.0f;
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 100.0f, tankLevelFromDistance(s, 60.0f));
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 2.5f, burnerLitersUsed(3600, 2.5f));
}

// Tank met inkepingen in het midden: daar zit minder liter per centimeter.
static void test_tank_table() {
  TankSettings s;
  s.shape = TankShape::Table;
  s.heightCm = 180.0f;
  s.capacityLiters = 2000.0f;
  s.table[0] = TankPoint{60.0f, 750.0f};
  s.table[1] = TankPoint{120.0f, 1250.0f};
  s.table[2] = TankPoint{180.0f, 2000.0f};
  s.tableCount = 3;
  TEST_ASSERT_FLOAT_WITHIN(0.5f, 0.0f, tankLiters(s, 0.0f));
  TEST_ASSERT_FLOAT_WITHIN(0.5f, 375.0f, tankLiters(s, 30.0f));    // onderste deel: 12,5 L/cm
  TEST_ASSERT_FLOAT_WITHIN(0.5f, 1000.0f, tankLiters(s, 90.0f));   // inkeping: 8,3 L/cm
  TEST_ASSERT_FLOAT_WITHIN(0.5f, 1625.0f, tankLiters(s, 150.0f));
  TEST_ASSERT_FLOAT_WITHIN(0.5f, 2000.0f, tankLiters(s, 180.0f));
  // Een rechte tank zou bij 90 cm de helft geven; de tabel geeft dat ook, maar bij 30 cm niet.
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 0.1875f, tankFillFraction(s, 30.0f));

  // Zonder punten valt de tabel terug op een rechte tank.
  s.tableCount = 0;
  TEST_ASSERT_FLOAT_WITHIN(0.5f, 1000.0f, tankLiters(s, 90.0f));
}

static void test_tank_hydrostatic_probe() {
  TankSettings s;  // bereik 200 cm waterkolom, dichtheid 0,84
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 0.0f, tankLevelFromCurrent(s, 4.0f));
  TEST_ASSERT_FLOAT_WITHIN(0.05f, 119.05f, tankLevelFromCurrent(s, 12.0f));
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 150.0f, tankLevelFromCurrent(s, 20.0f));  // begrensd op tankhoogte
  TEST_ASSERT_TRUE(std::isnan(tankLevelFromCurrent(s, 2.0f)));              // draadbreuk
  TEST_ASSERT_TRUE(std::isnan(tankLevelFromCurrent(s, 22.0f)));             // kortsluiting
}

static void test_a02_parser() {
  A02Parser p;
  const uint8_t good[] = {0xFF, 0x07, 0xA1, 0xA7};
  bool ready = false;
  for (uint8_t b : good) ready = p.feed(b);
  TEST_ASSERT_TRUE(ready);
  TEST_ASSERT_EQUAL_UINT16(1953, p.millimeters());

  // Foute controlesom wordt genegeerd, de vorige meting blijft staan.
  const uint8_t bad[] = {0xFF, 0x01, 0x02, 0x99};
  for (uint8_t b : bad) ready = p.feed(b);
  TEST_ASSERT_FALSE(ready);
  TEST_ASSERT_EQUAL_UINT16(1953, p.millimeters());

  // Rommel voor het frame wordt overgeslagen.
  const uint8_t noisy[] = {0x12, 0x34, 0xFF, 0x00, 0x64, 0x63};
  for (uint8_t b : noisy) ready = p.feed(b);
  TEST_ASSERT_TRUE(ready);
  TEST_ASSERT_EQUAL_UINT16(100, p.millimeters());
}

// --- Tijdschema --------------------------------------------------------------

static void test_schedule() {
  WeekSchedule w;
  TEST_ASSERT_TRUE(w.isActive(0, 0));        // leeg = altijd actief
  w.add(0x1F, 6 * 60, 22 * 60);              // ma-vr 06:00-22:00
  TEST_ASSERT_TRUE(w.isActive(0, 7 * 60));
  TEST_ASSERT_FALSE(w.isActive(0, 23 * 60));
  TEST_ASSERT_FALSE(w.isActive(5, 7 * 60));
}

static void test_schedule_over_midnight() {
  WeekSchedule w;
  w.add(1 << 4, 22 * 60, 2 * 60);            // vrijdag 22:00 tot zaterdag 02:00
  TEST_ASSERT_TRUE(w.isActive(4, 23 * 60));
  TEST_ASSERT_TRUE(w.isActive(5, 60));
  TEST_ASSERT_FALSE(w.isActive(5, 3 * 60));
  TEST_ASSERT_FALSE(w.isActive(4, 60));
}

void run_unit_tests() {
  RUN_TEST(test_curve_follows_line_and_limits);
  RUN_TEST(test_curve_shift_and_max);
  RUN_TEST(test_curve_linear_formula);
  RUN_TEST(test_curve_nonlinear_formula);
  RUN_TEST(test_burner_hysteresis);
  RUN_TEST(test_burner_min_on_and_min_off);
  RUN_TEST(test_burner_overshoot_cuts_min_on);
  RUN_TEST(test_burner_demand_removed);
  RUN_TEST(test_burner_max_temp_and_bad_sensor);
  RUN_TEST(test_dhw_hysteresis);
  RUN_TEST(test_dhw_eco_outside_schedule);
  RUN_TEST(test_dhw_timeout_and_lockout);
  RUN_TEST(test_dhw_legionella_once_per_window);
  RUN_TEST(test_dhw_disabled_or_bad_sensor);
  RUN_TEST(test_demand_thermostat);
  RUN_TEST(test_demand_home_assistant_with_timeout);
  RUN_TEST(test_demand_room_sensor);
  RUN_TEST(test_demand_room_sensor_fallbacks);
  RUN_TEST(test_tank_rectangular);
  RUN_TEST(test_tank_cylinder);
  RUN_TEST(test_tank_distance_and_consumption);
  RUN_TEST(test_tank_table);
  RUN_TEST(test_tank_hydrostatic_probe);
  RUN_TEST(test_a02_parser);
  RUN_TEST(test_schedule);
  RUN_TEST(test_schedule_over_midnight);
}
