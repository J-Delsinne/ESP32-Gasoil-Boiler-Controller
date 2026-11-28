#include <unity.h>

#include "Controller.h"
#include "Presets.h"
#include "SensorGuard.h"
#include "tests.h"

using namespace control;

// De ketelsensor zoals hij op 28 november 2026 aan de echte ketel uitviel: geldige berichten,
// maar bij elke meting (om de 3 seconden) een andere waarde. Vlak daarvoor mat hij 54,8 graden.
static const float kRealFailure[] = {-6.44f, 71.69f, 66.44f, 66.81f, 51.25f, 64.44f, 52.44f,
                                     50.56f, 32.19f, 42.19f, 47.94f, 51.94f, 57.31f, 97.44f};
static const int kRealFailureCount = sizeof(kRealFailure) / sizeof(kRealFailure[0]);
static const float kBeforeFailure = 54.8f;

// Voedt de bewaking zoals de firmware: elke seconde een regelstap, om de 3 seconden een nieuwe meting.
struct Feed {
  SensorGuard guard;
  Seconds now = 0;
  float out = NAN;
  void hold(float raw, Seconds seconds) {
    for (Seconds i = 0; i < seconds; i++) out = guard.update(now++, raw);
  }
};

static Inputs idleInputs(Seconds now) {
  Inputs in;
  in.now = now;
  in.boilerTemp = 30.0f;
  in.dhwTemp = 50.0f;
  in.outdoorTemp = 4.0f;
  return in;
}

// --- Bewaking van een sensor ---

static void test_guard_needs_calm_readings_before_trusting() {
  Feed f;
  f.hold(55.0f, GuardSettings().settleTime);
  TEST_ASSERT_TRUE(std::isnan(f.out));  // nog aan het inlopen
  f.hold(55.0f, 1);
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 55.0f, f.out);
  TEST_ASSERT_TRUE(f.guard.state() == SensorGuard::State::Ok);
}

// Een ketel die opwarmt en afkoelt, sneller dan een echte ketel kan: geen enkele melding.
static void test_guard_follows_a_heating_boiler() {
  Feed f;
  f.hold(20.0f, 60);
  float t = 20.0f;
  while (t < 85.0f) {  // 18 graden per minuut omhoog
    t += 0.9f;
    f.hold(t, 3);
    TEST_ASSERT_FLOAT_WITHIN(0.01f, t, f.out);
  }
  while (t > 50.0f) {  // 12 graden per minuut omlaag
    t -= 0.6f;
    f.hold(t, 3);
    TEST_ASSERT_FLOAT_WITHIN(0.01f, t, f.out);
  }
  TEST_ASSERT_EQUAL_UINT32(0, f.guard.glitchTotal());
  TEST_ASSERT_TRUE(f.guard.state() == SensorGuard::State::Ok);
}

static void test_guard_ignores_one_wrong_reading() {
  Feed f;
  f.hold(55.0f, 60);
  f.hold(12.0f, 3);  // één meting die niet kan kloppen
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 55.0f, f.out);  // de vorige waarde blijft gelden
  TEST_ASSERT_TRUE(f.guard.state() == SensorGuard::State::Holding);
  f.hold(55.2f, 3);
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 55.2f, f.out);
  TEST_ASSERT_TRUE(f.guard.state() == SensorGuard::State::Ok);
  TEST_ASSERT_FALSE(f.guard.unstable());
  TEST_ASSERT_EQUAL_UINT32(1, f.guard.glitchTotal());
}

// De echte uitval: binnen een halve minuut onbetrouwbaar, en tot dan nooit een waarde ver van de echte.
static void test_guard_rejects_the_real_failure() {
  Feed f;
  f.hold(kBeforeFailure, 60);
  Seconds start = f.now, unstableAt = 0;
  for (int round = 0; round < 20; round++) {
    for (int i = 0; i < kRealFailureCount; i++) {
      for (int k = 0; k < 3; k++) {
        f.hold(kRealFailure[i], 1);
        if (!std::isnan(f.out)) TEST_ASSERT_FLOAT_WITHIN(6.0f, kBeforeFailure, f.out);
        if (f.guard.unstable() && unstableAt == 0) unstableAt = f.now;
        if (unstableAt != 0) TEST_ASSERT_TRUE(std::isnan(f.out));  // eens onbetrouwbaar, blijft het zo
      }
    }
  }
  TEST_ASSERT_TRUE(unstableAt != 0);
  TEST_ASSERT_TRUE(unstableAt - start <= 30);
  TEST_ASSERT_TRUE(f.guard.unstable());
}

static void test_guard_trusts_again_only_after_five_calm_minutes() {
  Feed f;
  f.hold(kBeforeFailure, 60);
  for (int i = 0; i < kRealFailureCount; i++) f.hold(kRealFailure[i], 3);
  TEST_ASSERT_TRUE(f.guard.unstable());

  f.hold(60.0f, 200);  // rustig, maar nog niet lang genoeg
  TEST_ASSERT_TRUE(std::isnan(f.out));
  f.hold(20.0f, 3);    // opnieuw een sprong: de wachttijd begint opnieuw
  f.hold(60.0f, 299);
  TEST_ASSERT_TRUE(std::isnan(f.out));
  TEST_ASSERT_TRUE(f.guard.unstable());
  f.hold(60.0f, 5);
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 60.0f, f.out);
  TEST_ASSERT_FALSE(f.guard.unstable());
}

// Een sensor die plots een heel andere waarde geeft en daar blijft: eerst onbetrouwbaar,
// pas na vijf rustige minuten geldt het nieuwe niveau.
static void test_guard_gives_up_when_the_jump_stays() {
  Feed f;
  f.hold(55.0f, 60);
  f.hold(20.0f, 15);
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 55.0f, f.out);
  f.hold(20.0f, 2);
  TEST_ASSERT_TRUE(std::isnan(f.out));
  TEST_ASSERT_TRUE(f.guard.unstable());
  f.hold(20.0f, 300);
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 20.0f, f.out);
}

static void test_guard_settles_again_after_a_dropout() {
  Feed f;
  f.hold(55.0f, 60);
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 55.0f, f.out);
  f.hold(NAN, 5);
  TEST_ASSERT_TRUE(std::isnan(f.out));
  TEST_ASSERT_FALSE(f.guard.unstable());  // weg is niet hetzelfde als onbetrouwbaar
  f.hold(48.0f, GuardSettings().settleTime);
  TEST_ASSERT_TRUE(std::isnan(f.out));
  f.hold(48.0f, 1);
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 48.0f, f.out);
}

// --- De regeling met een onbetrouwbare ketelsensor ---

static void test_unstable_boiler_sensor_blocks_the_burner() {
  Settings s;
  Controller c;
  Inputs in = idleInputs(0);
  in.demand.thermostatContact = true;
  TEST_ASSERT_TRUE(c.update(s, in).burner);

  in.now = 10;
  in.boilerTemp = NAN;
  in.boilerUnstable = true;
  Outputs o = c.update(s, in);
  TEST_ASSERT_FALSE(o.burner);
  TEST_ASSERT_FALSE(o.chPump);
  TEST_ASSERT_FALSE(o.dhwPump);
  TEST_ASSERT_TRUE(o.state == State::Fault);
  TEST_ASSERT_TRUE(o.faults & FaultBoilerUnstable);
  TEST_ASSERT_FALSE(o.faults & FaultBoilerSensor);
}

// De echte uitval, door de bewaking en de regeling samen. Zonder bewaking start de brander op de
// foute waarden (ook in stand Uit, via de vorstbeveiliging); met bewaking blijft alles uit.
static void replayRealFailure(Mode mode, bool demand) {
  Settings s = factorySettings();
  s.mode = mode;
  Controller guarded, unguarded;
  Feed f;
  bool unguardedBurned = false;
  bool sawFault = false;

  auto step = [&](float raw) {
    f.hold(raw, 1);
    Inputs in = idleInputs(f.now);
    in.dhwTemp = 58.0f;  // geen vraag naar warm water
    in.outdoorTemp = -1.0f;
    in.demand.thermostatContact = demand;

    in.boilerTemp = raw;
    if (unguarded.update(s, in).burner) unguardedBurned = true;

    in.boilerTemp = f.out;
    in.boilerUnstable = f.guard.unstable();
    Outputs o = guarded.update(s, in);
    if (f.guard.unstable()) {
      TEST_ASSERT_FALSE(o.burner);
      TEST_ASSERT_FALSE(o.chPump);
      TEST_ASSERT_TRUE(o.state == State::Fault);
      TEST_ASSERT_TRUE(o.faults & FaultBoilerUnstable);
      sawFault = true;
    }
    if (mode == Mode::Off) TEST_ASSERT_FALSE(o.burner);  // geen valse vorstbeveiliging
  };

  // Eerst een gezonde sensor op een warme ketel.
  for (int i = 0; i < 60; i++) step(62.0f);
  // Dan de echte foutwaarden, een uur lang.
  for (int round = 0; round < 86; round++) {
    for (int i = 0; i < kRealFailureCount; i++) {
      for (int k = 0; k < 3; k++) step(kRealFailure[i]);
    }
  }
  TEST_ASSERT_TRUE(sawFault);
  TEST_ASSERT_TRUE(unguardedBurned);  // bewijst dat de test iets test: zonder bewaking ging het mis
}

static void test_real_failure_does_not_fire_the_burner_in_mode_off() { replayRealFailure(Mode::Off, false); }
static void test_real_failure_blocks_the_burner_while_heating() { replayRealFailure(Mode::Auto, true); }

// --- Brander aan, maar de ketel warmt niet op ---

static void test_burner_without_heat_rise_latches() {
  Settings s;
  Controller c;
  Inputs in = idleInputs(0);
  in.demand.thermostatContact = true;  // ketel 30 graden: brander aan, CV-pomp wacht
  Outputs o;
  for (Seconds t = 0; t < s.safety.noRiseTime; t++) {
    in.now = t;
    o = c.update(s, in);
    TEST_ASSERT_TRUE(o.burner);
    TEST_ASSERT_FALSE(o.chPump);
    TEST_ASSERT_EQUAL_UINT16(0, o.faults);
  }
  in.now = s.safety.noRiseTime;
  o = c.update(s, in);
  TEST_ASSERT_FALSE(o.burner);
  TEST_ASSERT_TRUE(o.state == State::Fault);
  TEST_ASSERT_TRUE(o.faults & FaultNoHeatRise);
  TEST_ASSERT_TRUE(c.latched());

  // Vergrendeld: ook een uur later en met andere temperaturen start de brander niet.
  for (Seconds t = 300; t < 3900; t += 10) {
    in.now = t;
    in.boilerTemp = t < 2000 ? 30.0f : 4.0f;  // zelfs niet voor de vorstbeveiliging
    o = c.update(s, in);
    TEST_ASSERT_FALSE(o.burner);
    TEST_ASSERT_TRUE(o.faults & FaultNoHeatRise);
  }

  // Na het wissen van de storing mag de brander weer.
  c.resetFaults();
  in.now = 4000;
  in.boilerTemp = 30.0f;
  o = c.update(s, in);
  TEST_ASSERT_TRUE(o.burner);
  TEST_ASSERT_FALSE(o.faults & FaultNoHeatRise);
}

// Een ketel die traag maar echt opwarmt (1 graad per minuut) is in orde.
static void test_slowly_heating_boiler_is_fine() {
  Settings s;
  Controller c;
  Inputs in = idleInputs(0);
  in.boilerTemp = 20.0f;
  in.demand.thermostatContact = true;
  for (Seconds t = 0; t < 1200; t++) {
    in.now = t;
    in.boilerTemp = 20.0f + (float)t / 60.0f;
    Outputs o = c.update(s, in);
    TEST_ASSERT_TRUE(o.burner);
    TEST_ASSERT_EQUAL_UINT16(0, o.faults);
  }
  TEST_ASSERT_FALSE(c.latched());
}

// In schaduwmodus sturen de oude thermostaten: de ketel volgt onze brander dan niet.
static void test_no_heat_rise_is_ignored_in_shadow_mode() {
  Settings s;
  Controller c;
  Inputs in = idleInputs(0);
  in.demand.thermostatContact = true;
  in.outputsLive = false;
  for (Seconds t = 0; t < 1800; t++) {
    in.now = t;
    Outputs o = c.update(s, in);
    TEST_ASSERT_EQUAL_UINT16(0, o.faults);
  }
  TEST_ASSERT_FALSE(c.latched());
}

// Draait een pomp, dan gaat de warmte ergens heen en mag de keteltemperatuur vlak blijven.
static void test_running_pump_pauses_the_heat_rise_watch() {
  Settings s;
  Controller c;
  Inputs in = idleInputs(0);
  in.boilerTemp = 60.0f;
  in.dhwTemp = 40.0f;  // buffervat laadt: brander en boilerpomp aan
  for (Seconds t = 0; t < 900; t++) {
    in.now = t;
    Outputs o = c.update(s, in);
    TEST_ASSERT_TRUE(o.burner);
    TEST_ASSERT_TRUE(o.dhwPump);
    TEST_ASSERT_FALSE(o.faults & FaultNoHeatRise);
  }
}

// --- De aanvoersensor als tweede begrenzing ---

static void test_flow_sensor_is_a_second_limit() {
  Settings s;
  s.curve.minTarget = 80.0f;  // hoge stooklijn: de brander brandt bij een ketel van 70 graden
  s.curve.maxTarget = 85.0f;
  Controller c;
  Inputs in = idleInputs(0);
  in.boilerTemp = 70.0f;
  in.flowTemp = 68.0f;
  in.demand.thermostatContact = true;
  Outputs o = c.update(s, in);
  TEST_ASSERT_TRUE(o.burner);

  // De ketelsensor zegt 70, maar de aanvoer haalt het maximum: brander uit, ook binnen de minimale looptijd.
  in.now = 10;
  in.flowTemp = s.burner.maxTemp;
  o = c.update(s, in);
  TEST_ASSERT_FALSE(o.burner);
  TEST_ASSERT_EQUAL_UINT16(0, o.faults);

  // Zolang de aanvoer zo warm is, start de brander niet opnieuw, ook niet na de rusttijd.
  in.now = 10 + s.burner.minOff + 60;
  o = c.update(s, in);
  TEST_ASSERT_FALSE(o.burner);
  in.flowTemp = 75.0f;
  in.now += 1;
  o = c.update(s, in);
  TEST_ASSERT_TRUE(o.burner);

  // Nog warmer: oververhitting, pompen aan om warmte af te voeren.
  in.now += 10;
  in.flowTemp = s.overheatTemp + 1.0f;
  o = c.update(s, in);
  TEST_ASSERT_FALSE(o.burner);
  TEST_ASSERT_TRUE(o.chPump);
  TEST_ASSERT_TRUE(o.dhwPump);
  TEST_ASSERT_TRUE(o.faults & FaultOverheat);

  in.now += 10;
  in.flowTemp = s.overheatTemp - 11.0f;
  o = c.update(s, in);
  TEST_ASSERT_FALSE(o.faults & FaultOverheat);
}

// Ook zonder bruikbare ketelsensor voert de sturing warmte af als de aanvoer te warm wordt.
static void test_overheat_on_flow_sensor_without_boiler_sensor() {
  Settings s;
  Controller c;
  Inputs in = idleInputs(0);
  in.boilerTemp = NAN;
  in.boilerUnstable = true;
  in.flowTemp = s.overheatTemp + 2.0f;
  Outputs o = c.update(s, in);
  TEST_ASSERT_FALSE(o.burner);
  TEST_ASSERT_TRUE(o.chPump);
  TEST_ASSERT_TRUE(o.faults & FaultOverheat);
  TEST_ASSERT_TRUE(o.faults & FaultBoilerUnstable);
}

// --- Ketelsensor tegen aanvoersensor ---

// Zoals aan de echte ketel na de uitval: de ketelsensor mat rustig 9 graden terwijl de aanvoer
// 64 graden was. Rustig, dus de sprongbewaking ziet niets; de kruiscontrole wel.
static void test_boiler_far_colder_than_flow_blocks_and_latches() {
  Settings s = factorySettings();
  Controller c;
  Inputs in = idleInputs(0);
  in.boilerTemp = 9.0f;
  in.flowTemp = 64.0f;
  in.dhwTemp = 58.0f;
  in.demand.thermostatContact = true;
  Outputs o;
  for (Seconds t = 0; t < 600; t++) {
    in.now = t;
    o = c.update(s, in);
    TEST_ASSERT_FALSE(o.burner);  // geen seconde branden op een waarde die niet kan kloppen
    TEST_ASSERT_TRUE(o.faults & FaultBoilerMismatch);
    TEST_ASSERT_TRUE(o.state == State::Fault);
    TEST_ASSERT_EQUAL(t >= s.safety.flowAboveTime, c.latched());
  }

  // Vergrendeld: ook als de aanvoer intussen is afgekoeld, start de brander niet.
  in.now = 700;
  in.flowTemp = 20.0f;
  o = c.update(s, in);
  TEST_ASSERT_FALSE(o.burner);
  TEST_ASSERT_TRUE(o.faults & FaultBoilerMismatch);

  c.resetFaults();
  in.now = 701;
  o = c.update(s, in);
  TEST_ASSERT_TRUE(o.burner);
  TEST_ASSERT_EQUAL_UINT16(0, o.faults);
}

// Een kort verschil (een leiding die nog warm is) vergrendelt niet.
static void test_brief_mismatch_does_not_latch() {
  Settings s;
  Controller c;
  Inputs in = idleInputs(0);
  in.boilerTemp = 30.0f;
  in.flowTemp = 60.0f;
  in.demand.thermostatContact = true;
  for (Seconds t = 0; t < s.safety.flowAboveTime - 1; t++) {
    in.now = t;
    TEST_ASSERT_FALSE(c.update(s, in).burner);
  }
  in.now = s.safety.flowAboveTime;
  in.flowTemp = 40.0f;
  Outputs o = c.update(s, in);
  TEST_ASSERT_FALSE(c.latched());
  TEST_ASSERT_EQUAL_UINT16(0, o.faults);
  TEST_ASSERT_TRUE(o.burner);
}

// Een ketel die wat kouder is dan een stilstaande, nog warme aanvoerleiding is gewoon.
static void test_boiler_a_bit_colder_than_flow_is_fine() {
  Settings s;
  Controller c;
  Inputs in = idleInputs(0);
  in.boilerTemp = 50.0f;
  in.flowTemp = 70.0f;
  for (Seconds t = 0; t < 1800; t++) {
    in.now = t;
    TEST_ASSERT_EQUAL_UINT16(0, c.update(s, in).faults);
  }
  TEST_ASSERT_FALSE(c.latched());
}

// Een meting die heen en weer gaat rond dezelfde waarde is geen opwarmen: de vergrendeling komt toch.
static void test_noisy_reading_does_not_count_as_heat_rise() {
  Settings s;
  Controller c;
  Inputs in = idleInputs(0);
  in.demand.thermostatContact = true;
  uint32_t seed = 12345;
  bool tripped = false;
  for (Seconds t = 0; t < 600 && !tripped; t++) {
    if (t % 3 == 0) {  // om de 3 seconden een nieuwe meting, tot 2 graden naast de 9
      seed = seed * 1664525u + 1013904223u;
      in.boilerTemp = 9.0f + ((float)((seed >> 8) % 4001) / 1000.0f - 2.0f);
    }
    in.now = t;
    Outputs o = c.update(s, in);
    tripped = (o.faults & FaultNoHeatRise) != 0;
  }
  TEST_ASSERT_TRUE(tripped);
  TEST_ASSERT_TRUE(c.latched());
}

// Zonder aanvoersensor verandert er niets.
static void test_missing_flow_sensor_changes_nothing() {
  Settings s;
  Controller c;
  Inputs in = idleInputs(0);
  in.boilerTemp = 50.0f;
  in.demand.thermostatContact = true;
  TEST_ASSERT_TRUE(std::isnan(in.flowTemp));
  Outputs o = c.update(s, in);
  TEST_ASSERT_TRUE(o.burner);
  TEST_ASSERT_EQUAL_UINT16(0, o.faults);
}

void run_safety_tests() {
  RUN_TEST(test_guard_needs_calm_readings_before_trusting);
  RUN_TEST(test_guard_follows_a_heating_boiler);
  RUN_TEST(test_guard_ignores_one_wrong_reading);
  RUN_TEST(test_guard_rejects_the_real_failure);
  RUN_TEST(test_guard_trusts_again_only_after_five_calm_minutes);
  RUN_TEST(test_guard_gives_up_when_the_jump_stays);
  RUN_TEST(test_guard_settles_again_after_a_dropout);
  RUN_TEST(test_unstable_boiler_sensor_blocks_the_burner);
  RUN_TEST(test_real_failure_does_not_fire_the_burner_in_mode_off);
  RUN_TEST(test_real_failure_blocks_the_burner_while_heating);
  RUN_TEST(test_burner_without_heat_rise_latches);
  RUN_TEST(test_slowly_heating_boiler_is_fine);
  RUN_TEST(test_no_heat_rise_is_ignored_in_shadow_mode);
  RUN_TEST(test_running_pump_pauses_the_heat_rise_watch);
  RUN_TEST(test_noisy_reading_does_not_count_as_heat_rise);
  RUN_TEST(test_flow_sensor_is_a_second_limit);
  RUN_TEST(test_overheat_on_flow_sensor_without_boiler_sensor);
  RUN_TEST(test_missing_flow_sensor_changes_nothing);
  RUN_TEST(test_boiler_far_colder_than_flow_blocks_and_latches);
  RUN_TEST(test_brief_mismatch_does_not_latch);
  RUN_TEST(test_boiler_a_bit_colder_than_flow_is_fine);
}
