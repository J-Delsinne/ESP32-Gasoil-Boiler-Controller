// Mazoutketel-sturing voor ESP32-WROOM-32 + relaisbord TS0012.
// De regellogica staat in lib/control; dit bestand koppelt ze aan de hardware.
#ifdef ARDUINO
#include <Arduino.h>
#include <DHTesp.h>
#include <Preferences.h>
#include <esp_task_wdt.h>
#include <esp_timer.h>
#include <nvs_flash.h>

#include "App.h"
#include "Pins.h"
#include "SensorGuard.h"
#include "hal/Inputs.h"

using namespace control;

AppConfig cfg;
Relays relays;
TempSensors temps;
TankUltrasonic tank;
Net net;
History history;
Usage usage;
Live live;
Sim sim;
Controller controller;
Outputs lastOut;
float roomTemp = NAN;      // stookruimte (DHT11)
float roomHumidity = NAN;
bool inputNow[3] = {false, false, false};

static DHTesp dht;
static OptoInput inThermostat(PIN_IN_THERMOSTAT);
static OptoInput inAutoSwitch(PIN_IN_AUTO_SWITCH);
static OptoInput inBurnerFault(PIN_IN_BURNER_FAULT);
// Bewaking per sensor: alleen metingen die bij de vorige passen gaan naar de regeling.
static SensorGuard guardBoiler, guardDhw, guardOutdoor, guardFlow;
// Een sensor op een leiding verandert veel sneller dan een sensor in de ketel of het vat.
static GuardSettings pipeGuard() {
  GuardSettings g;
  g.maxStep = 10.0f;
  g.maxRate = 3.0f;
  return g;
}
static HwConfig appliedHw;
static String appliedMqtt;
static Seconds haLastSeen = 0;   // laatste moment waarop Home Assistant bereikbaar was
static bool haSeen = false;
static uint32_t runBase = 0;     // branderseconden van voor deze opstart
static uint32_t startsBase = 0;
static uint32_t savedRun = 0;
static uint32_t lastTick = 0;
static uint32_t lastDht = 0;
static uint32_t lastStatus = 0;
static uint32_t lastHistory = 0;
static uint32_t lastStatSave = 0;

Seconds uptimeSeconds() { return (Seconds)(esp_timer_get_time() / 1000000LL); }
// In simulatie tellen de nagebootste branderuren mee voor de weergave, maar ze
// worden nooit bewaard.
uint32_t burnerRunTotal() {
  return runBase + (sim.active ? sim.controller.burnerRunSeconds(sim.now) : controller.burnerRunSeconds(uptimeSeconds()));
}
uint32_t burnerStartsTotal() {
  return startsBase + (sim.active ? sim.controller.burnerStarts() : controller.burnerStarts());
}

static void saveStats(bool force = false) {
  if (sim.active) return;  // nagebootste cijfers komen nooit in het geheugen
  uint32_t run = burnerRunTotal();
  if (run == savedRun && !force) return;
  Preferences p;
  p.begin("stat", false);
  p.putULong("run", run);
  p.putULong("starts", burnerStartsTotal());
  usage.save(p);
  p.end();
  savedRun = run;
}

void applyConfigChange() {
  saveConfig(cfg);
  // Alleen bij een andere relaisindeling of schaduwmodus alles even loslaten;
  // een gewone instelling mag de brander niet onderbreken.
  if (cfg.hw.shadow != appliedHw.shadow || cfg.hw.simulation != appliedHw.simulation || cfg.hw.burnerRelay != appliedHw.burnerRelay ||
      cfg.hw.chPumpRelay != appliedHw.chPumpRelay || cfg.hw.dhwPumpRelay != appliedHw.dhwPumpRelay) {
    relays.allOff();
  }
  appliedHw = cfg.hw;
  inThermostat.setActiveHigh(cfg.hw.inputsActiveHigh);
  inAutoSwitch.setActiveHigh(cfg.hw.inputsActiveHigh);
  inBurnerFault.setActiveHigh(cfg.hw.inputsActiveHigh);
  net.setApPassword(cfg.apPassword);

  String mq = String(cfg.mqttEnabled) + "|" + cfg.mqttHost + "|" + cfg.mqttPort + "|" + cfg.mqttUser +
              "|" + cfg.mqttPassword;
  if (mq != appliedMqtt) {
    appliedMqtt = mq;
    mqttConfigChanged();
  }
}

// Volledige fabrieksreset: wist het hele instellingengeheugen (instellingen, wifi, wachtwoorden,
// toewijzing van de sensoren, tellers) en herstart. Daarna start de sturing zoals een nieuw toestel:
// in schaduwmodus, met de open hotspot voor de eerste instelling.
void factoryReset() {
  relays.allOff();
  Serial.println("Fabrieksreset: alles wordt gewist, daarna herstart de sturing.");
  Serial.flush();
  nvs_flash_deinit();
  nvs_flash_erase();
  delay(200);
  ESP.restart();
}

// Een vergrendelde storing wissen, nadat de oorzaak is nagekeken.
void resetFaults() {
  controller.resetFaults();
  sim.controller.resetFaults();
  Serial.println("Storing gewist.");
}

static const char* stateName(State s) {
  switch (s) {
    case State::Off: return "UIT";
    case State::Manual: return "MANUEEL";
    case State::Standby: return "STANDBY";
    case State::DhwCharge: return "BOILER LADEN";
    case State::Heating: return "CV";
    case State::PostRun: return "NADRAAI";
    case State::Frost: return "VORST";
    case State::Fault: return "STORING";
  }
  return "?";
}

static void printTemp(const char* label, float t) {
  if (isnan(t)) Serial.printf("  %-12s --\n", label);
  else Serial.printf("  %-12s %.1f C\n", label, t);
}

static void printStatus() {
  Serial.printf("\n[%lu s] toestand %s%s\n", (unsigned long)uptimeSeconds(), stateName(lastOut.state),
                sim.active ? "  (SIMULATIE: nagebootste ketel, relais uit)"
                : cfg.hw.shadow ? "  (SCHADUWMODUS: relais worden niet gestuurd)" : "");
  printTemp("ketel", live.boiler);
  printTemp("buffervat", live.dhw);
  printTemp("aanvoer", live.flow);
  printTemp("retour", live.ret);
  printTemp("buiten", live.outdoor);
  printTemp("stookruimte", roomTemp);
  if (!isnan(roomHumidity)) Serial.printf("  vocht        %.0f %%\n", roomHumidity);
  if (isnan(lastOut.boilerTarget)) Serial.println("  keteldoel    geen vraag");
  else Serial.printf("  keteldoel    %.1f C\n", lastOut.boilerTarget);
  Serial.printf("  uitleg       %s\n", explainActivity().c_str());
  Serial.printf("  verwarming   %s\n", explainChDemand().c_str());
  Serial.printf("  warm water   %s\n", explainDhwDemand().c_str());
  Serial.printf("  gevraagd     brander %d, CV-pomp %d, boilerpomp %d\n", lastOut.burner,
                lastOut.chPump, lastOut.dhwPump);
  Serial.printf("  relais       1:%d 2:%d 3:%d 4:%d\n", relays.get(0), relays.get(1), relays.get(2),
                relays.get(3));
  float dist = live.tankDistance;
  if (isnan(dist)) {
    Serial.println("  tank         geen meting");
  } else {
    float level = tankLevelFromDistance(cfg.settings.tank, dist);
    Serial.printf("  tank         %.0f L (%.0f %%), afstand %.1f cm\n",
                  tankLiters(cfg.settings.tank, level),
                  tankFillFraction(cfg.settings.tank, level) * 100.0f, dist);
  }
  Serial.printf("  brander      %lu starts, %lu s gedraaid\n", (unsigned long)burnerStartsTotal(),
                (unsigned long)burnerRunTotal());
  if (net.connected()) {
    Serial.printf("  netwerk      %s, http://%s of http://%s.local\n", net.ssid().c_str(),
                  net.ip().c_str(), Net::kHostname);
  } else if (net.apActive() && net.setupMode()) {
    Serial.printf("  netwerk      eerste setup: open hotspot '%s', http://%s/setup\n", Net::kApSsid,
                  net.ip().c_str());
  } else if (net.apActive()) {
    Serial.printf("  netwerk      wifi weg: hotspot '%s' (wachtwoord '%s'), http://%s\n", Net::kApSsid,
                  net.apPassword().c_str(), net.ip().c_str());
  } else {
    Serial.println("  netwerk      verbinden...");
  }
  if (lastOut.faults || live.unstable) {
    Serial.print("  storingen   ");
    if (lastOut.faults & FaultNoHeatRise) Serial.print(" ketel-warmt-niet-op(vergrendeld: 'storing wissen')");
    if (lastOut.faults & FaultBoilerMismatch) Serial.print(" ketelsensor-veel-kouder-dan-aanvoer('storing wissen' na nakijken)");
    if (lastOut.faults & FaultBoilerUnstable) Serial.print(" ketelsensor-springt");
    if (live.unstable & UnstableDhw) Serial.print(" vatsensor-springt");
    if (live.unstable & UnstableOutdoor) Serial.print(" buitensensor-springt");
    if (live.unstable & UnstableFlow) Serial.print(" aanvoersensor-springt");
    if (lastOut.faults & FaultBoilerSensor) Serial.print(" ketelsensor");
    if (lastOut.faults & FaultDhwSensor) Serial.print(" vatsensor");
    if (lastOut.faults & FaultOutdoorSensor) Serial.print(" buitensensor");
    if (lastOut.faults & FaultBurnerLockout) Serial.print(" branderstoring");
    if (lastOut.faults & FaultOverheat) Serial.print(" oververhitting");
    if (lastOut.faults & FaultDemandFallback) Serial.print(" vraagbron-terugval");
    if (lastOut.faults & FaultDhwTimeout) Serial.print(" boiler-laadtijd");
    Serial.println();
  }
}

static void printHelp() {
  Serial.println(
      "\nCommando's:\n"
      "  status                     toon alle metingen en uitgangen\n"
      "  scan                       lijst de sensoren op bus A\n"
      "  dht                        controleer de DHT11 van de stookruimte\n"
      "  assign <rol> <nr>          rol = ketel | vat | aanvoer | retour, nr uit 'scan'\n"
      "  wifi <naam> <wachtwoord>   wifi instellen en herstarten\n"
      "  set schaduw <0|1>          1 = alleen meten en loggen, 0 = relais echt sturen\n"
      "  set thermostaat <0|1>      ingang kamerthermostaat aangesloten\n"
      "  set schakelaar <0|1>       ingang Auto/Manueel aangesloten\n"
      "  set storing <0|1>          ingang branderstoring aangesloten\n"
      "  set relais <functie> <nr>  functie = brander | cv | boiler, nr = 1..4\n"
      "  set wachtwoord             wachtwoord van de interface wissen\n"
      "  set hotspot [wachtwoord]   wachtwoord van de nood-hotspot (8 tot 63 tekens; leeg = standaard)\n"
      "  test <nr>                  relais 2 s inschakelen (alleen in schaduwmodus)\n"
      "  storing wissen             een vergrendelde storing wissen, na het nakijken van de oorzaak\n"
      "  fabrieksreset regeling     stooklijn, brander en warm water terug naar de fabriekswaarden\n"
      "  fabrieksreset alles        alles wissen, ook wifi, wachtwoorden en tellers, en herstarten\n");
}

static void handleScan() {
  uint8_t n = temps.scan();
  Serial.printf("%u sensor(en) op bus A:\n", n);
  for (uint8_t i = 0; i < n; i++) {
    DeviceAddress a;
    if (!temps.addressAt(i, a)) continue;
    Serial.printf("  %u: ", i);
    for (uint8_t b = 0; b < 8; b++) Serial.printf("%02X", a[b]);
    Serial.printf("  %.1f C\n", temps.tempOf(a));
  }
}

// Diagnose van de DHT11: eerst het rustniveau van de datalijn, dan een uitlezing.
// Met de interne pull-down blijft de lijn alleen hoog als er een weerstand naar
// 3,3 V aan hangt, dus als de sensor gevoed en verbonden is.
static void handleDht() {
  pinMode(PIN_DHT, INPUT_PULLDOWN);
  delay(10);
  bool highWithDown = digitalRead(PIN_DHT);
  pinMode(PIN_DHT, INPUT_PULLUP);
  delay(10);
  bool highWithUp = digitalRead(PIN_DHT);
  pinMode(PIN_DHT, INPUT);

  Serial.printf("DHT11 op GPIO%u\n", PIN_DHT);
  if (highWithDown) {
    Serial.println("  datalijn   hoog: er hangt een gevoede sensor of weerstand aan");
  } else if (highWithUp) {
    Serial.println("  datalijn   los: niets verbonden met deze pin, of er ontbreekt een weerstand naar 3,3 V");
  } else {
    Serial.println("  datalijn   laag: sensor krijgt geen voeding, VCC en GND gewisseld, of sluiting naar GND");
  }

  delay(2100);  // de sensor heeft rust nodig tussen twee uitlezingen
  esp_task_wdt_reset();
  TempAndHumidity v = dht.getTempAndHumidity();
  switch (dht.getStatus()) {
    case DHTesp::ERROR_NONE:
      Serial.printf("  uitlezing  goed: %.1f C, %.0f %%\n", v.temperature, v.humidity);
      break;
    case DHTesp::ERROR_TIMEOUT:
      Serial.println("  uitlezing  geen antwoord van de sensor");
      break;
    default:
      Serial.println("  uitlezing  antwoord met fouten (controlesom klopt niet)");
      break;
  }
}

static void handleLine(String line) {
  line.trim();
  if (line.length() == 0) return;
  char cmd[16] = "", a1[33] = "", a2[65] = "", a3[16] = "";
  sscanf(line.c_str(), "%15s %32s %64s %15s", cmd, a1, a2, a3);

  if (!strcmp(cmd, "status")) {
    printStatus();
  } else if (!strcmp(cmd, "scan")) {
    handleScan();
  } else if (!strcmp(cmd, "dht")) {
    handleDht();
  } else if (!strcmp(cmd, "wifi")) {
    if (a1[0] == 0) {
      Serial.println("Gebruik: wifi <naam> <wachtwoord>");
      return;
    }
    net.setCredentials(a1, a2);
    Serial.println("Wifi bewaard, herstarten...");
    relays.allOff();
    delay(200);
    ESP.restart();
  } else if (!strcmp(cmd, "assign")) {
    int role = !strcmp(a1, "ketel") ? TempSensors::Boiler
               : !strcmp(a1, "vat") ? TempSensors::Dhw
               : !strcmp(a1, "aanvoer") ? TempSensors::Flow
               : !strcmp(a1, "retour") ? TempSensors::Return
               : -1;
    if (role < 0 || a2[0] == 0) {
      Serial.println("Gebruik: assign <ketel|vat|aanvoer|retour> <nr>");
    } else if (temps.assign((TempSensors::Role)role, (uint8_t)atoi(a2))) {
      Serial.printf("Sensor %s toegewezen aan %s.\n", a2, a1);
    } else {
      Serial.println("Die sensor bestaat niet; doe eerst 'scan'.");
    }
  } else if (!strcmp(cmd, "set")) {
    bool on = atoi(a2) != 0;
    if (!strcmp(a1, "schaduw")) {
      cfg.hw.shadow = on;
    } else if (!strcmp(a1, "thermostaat")) {
      cfg.hw.thermostatInput = on;
    } else if (!strcmp(a1, "schakelaar")) {
      cfg.hw.autoSwitchInput = on;
    } else if (!strcmp(a1, "storing")) {
      cfg.hw.faultInput = on;
    } else if (!strcmp(a1, "wachtwoord")) {
      cfg.password = "";
    } else if (!strcmp(a1, "hotspot")) {
      const size_t n = strlen(a2);
      if (n != 0 && (n < 8 || n > 63)) {
        Serial.println("Gebruik: set hotspot <wachtwoord van 8 tot 63 tekens>, of zonder wachtwoord voor de standaardwaarde");
        return;
      }
      cfg.apPassword = a2;
    } else if (!strcmp(a1, "relais")) {
      int nr = atoi(a3);
      uint8_t* target = !strcmp(a2, "brander") ? &cfg.hw.burnerRelay
                        : !strcmp(a2, "cv") ? &cfg.hw.chPumpRelay
                        : !strcmp(a2, "boiler") ? &cfg.hw.dhwPumpRelay
                        : nullptr;
      if (!target || nr < 1 || nr > Relays::kCount) {
        Serial.println("Gebruik: set relais <brander|cv|boiler> <1..4>");
        return;
      }
      *target = (uint8_t)(nr - 1);
    } else {
      printHelp();
      return;
    }
    applyConfigChange();
    Serial.println("Bewaard.");
  } else if (!strcmp(cmd, "fabrieksreset")) {
    if (!strcmp(a1, "regeling")) {
      resetRegulation(cfg);
      applyConfigChange();
      Serial.println("De regeling staat terug op de fabriekswaarden.");
    } else if (!strcmp(a1, "alles")) {
      factoryReset();
    } else {
      Serial.println("Gebruik: fabrieksreset regeling  of  fabrieksreset alles");
    }
  } else if (!strcmp(cmd, "storing")) {
    if (!strcmp(a1, "wissen")) resetFaults();
    else Serial.println("Gebruik: storing wissen");
  } else if (!strcmp(cmd, "test")) {
    int nr = atoi(a1);
    if (!cfg.hw.shadow) {
      Serial.println("Testen kan alleen in schaduwmodus (set schaduw 1).");
    } else if (nr < 1 || nr > Relays::kCount) {
      Serial.println("Gebruik: test <1..4>");
    } else {
      relays.pulse((uint8_t)(nr - 1), 2000);
      Serial.printf("Relais %d 2 s aan.\n", nr);
    }
  } else {
    printHelp();
  }
}

static void consoleLoop() {
  static String buffer;
  while (Serial.available()) {
    char c = (char)Serial.read();
    if (c == '\n' || c == '\r') {
      handleLine(buffer);
      buffer = "";
    } else if (buffer.length() < 120) {
      buffer += c;
    }
  }
}

// Tijdschema's en de CV-vraag van Home Assistant: gelijk voor echt en simulatie.
static void fillCommonInputs(Inputs& in) {
  // CV-vraag van Home Assistant: geldig zolang de broker en Home Assistant
  // bereikbaar zijn. Daarna loopt de wachttijd en neemt de reservebron over.
  if (mqttHaAlive() && mqttDemandKnown()) {
    haSeen = true;
    haLastSeen = in.now;
  }
  in.demand.haSeen = haSeen;
  in.demand.haLastSeen = haLastSeen;
  in.demand.haDemand = mqttDemand();

  // Tijdschema's werken zodra de klok gelijk staat; tot dan geldt comfort.
  struct tm t;
  if (getLocalTime(&t, 0)) {
    uint8_t day = (uint8_t)((t.tm_wday + 6) % 7);  // 0 = maandag
    uint16_t minute = (uint16_t)(t.tm_hour * 60 + t.tm_min);
    in.dhwScheduleActive = cfg.dhwSchedule.isActive(day, minute);
    in.demand.scheduleActive = cfg.chSchedule.isActive(day, minute);
    int32_t sinceStart = ((int32_t)day * 1440 + minute) -
                         ((int32_t)cfg.legionellaDay * 1440 + cfg.legionellaStartMin);
    in.legionellaWindow = ((sinceStart + 10080) % 10080) < 180;
  }
}

static void report(const Outputs& out, Seconds now) {
  if (out.state != lastOut.state || out.burner != lastOut.burner || out.chPump != lastOut.chPump ||
      out.dhwPump != lastOut.dhwPump || out.faults != lastOut.faults) {
    Serial.printf("[%lu s] %s: brander %d, CV-pomp %d, boilerpomp %d, storingen 0x%02X\n",
                  (unsigned long)now, stateName(out.state), out.burner, out.chPump, out.dhwPump,
                  out.faults);
  }
  lastOut = out;
}

static uint8_t historyFlags(const Outputs& o) {
  return (o.burner ? History::Burner : 0) | (o.chPump ? History::ChPump : 0) |
         (o.dhwPump ? History::DhwPump : 0);
}

// ---- Simulatie ----

void simReset() {
  sim.plant = PlantSim();
  sim.plant.boiler = 45.0f;
  sim.plant.dhw = 48.0f;
  sim.controller = Controller();
  sim.now = 0;
  sim.tapUntil = 0;
  sim.thermostat = false;
  sim.tankLevelCm = cfg.settings.tank.heightCm * 0.65f;
  history.clear();
  haSeen = false;
}

// Eén gesimuleerde seconde: de regeling krijgt de nagebootste ketel te zien.
static Outputs simStep() {
  sim.now++;
  PlantSim& p = sim.plant;
  if (p.room <= sim.roomSetpoint - 0.3f) sim.thermostat = true;
  else if (p.room >= sim.roomSetpoint) sim.thermostat = false;
  p.tapKw = sim.now < sim.tapUntil ? 15.0f : 0.0f;

  Inputs in;
  in.now = sim.now;
  in.boilerTemp = p.boiler;
  in.dhwTemp = p.dhw;
  in.outdoorTemp = p.outdoor;
  in.demand.thermostatContact = sim.thermostat;
  in.demand.roomTemp = p.room;
  fillCommonInputs(in);

  Outputs out = sim.controller.update(cfg.settings, in);
  p.step(out, 1.0f);
  if (out.burner && cfg.settings.tank.capacityLiters > 0.0f) {
    float cmPerLiter = cfg.settings.tank.heightCm / cfg.settings.tank.capacityLiters;
    sim.tankLevelCm -= cfg.nozzleLph / 3600.0f * cmPerLiter;
    if (sim.tankLevelCm < 0.0f) sim.tankLevelCm = 0.0f;
  }
  if (sim.now % 60 == 0) history.add(p.boiler, p.dhw, p.outdoor, historyFlags(out));
  return out;
}

static void simTick() {
  if (!sim.active) {
    sim.active = true;
    relays.allOff();
    simReset();
    Serial.println("SIMULATIE gestart: nagebootste ketel, de relais blijven uit.");
  }
  Outputs out = lastOut;
  uint8_t steps = sim.speed < 1 ? 1 : sim.speed;
  for (uint8_t i = 0; i < steps; i++) out = simStep();
  report(out, sim.now);

  live.boiler = sim.plant.boiler;
  live.dhw = sim.plant.dhw;
  live.outdoor = sim.plant.outdoor;
  live.unstable = 0;
  live.flow = sim.plant.flowTemp(out);
  live.ret = sim.plant.returnTemp(out);
  live.tankDistance = cfg.settings.tank.heightCm - sim.tankLevelCm + cfg.settings.tank.sensorOffsetCm;
}

// Eén regelstap per seconde.
static void tick() {
  if (cfg.hw.simulation) {
    simTick();
    return;
  }
  if (sim.active) {
    sim.active = false;
    history.clear();
    Serial.println("SIMULATIE gestopt: terug naar de echte sensoren.");
  }

  live.boiler = temps.get(TempSensors::Boiler);
  live.dhw = temps.get(TempSensors::Dhw);
  live.flow = temps.get(TempSensors::Flow);
  live.ret = temps.get(TempSensors::Return);
  live.outdoor = temps.outdoor();
  live.tankDistance = tank.distanceCm();

  // De regeling krijgt alleen metingen die bij de vorige passen (SensorGuard.h). Een sensor die
  // springt, telt als defect: voor de ketelsensor betekent dat brander uit.
  Inputs in;
  in.now = uptimeSeconds();
  in.boilerTemp = guardBoiler.update(in.now, live.boiler);
  in.boilerUnstable = guardBoiler.unstable();
  in.dhwTemp = guardDhw.update(in.now, live.dhw);
  in.outdoorTemp = guardOutdoor.update(in.now, live.outdoor);
  in.flowTemp = guardFlow.update(in.now, live.flow, pipeGuard());
  live.unstable = (guardBoiler.unstable() ? UnstableBoiler : 0) | (guardDhw.unstable() ? UnstableDhw : 0) |
                  (guardOutdoor.unstable() ? UnstableOutdoor : 0) | (guardFlow.unstable() ? UnstableFlow : 0);
  in.outputsLive = !cfg.hw.shadow;
  in.autoSwitch = cfg.hw.autoSwitchInput ? inAutoSwitch.active() : true;
  in.burnerLockout = cfg.hw.faultInput && inBurnerFault.active();
  in.demand.thermostatContact = cfg.hw.thermostatInput && inThermostat.active();
  fillCommonInputs(in);

  Outputs out = controller.update(cfg.settings, in);
  report(out, in.now);

  // Nieuwe dag, maand of jaar: verbruik van de vorige periode vastleggen.
  if (usage.update(burnerRunTotal())) saveStats(true);

  if (!cfg.hw.shadow) {
    relays.set(cfg.hw.burnerRelay, out.burner);
    relays.set(cfg.hw.chPumpRelay, out.chPump);
    relays.set(cfg.hw.dhwPumpRelay, out.dhwPump);
  }
}

void setup() {
  relays.begin();  // eerst de relais in een veilige toestand
  Serial.begin(115200);
#if ARDUINO_USB_CDC_ON_BOOT
  // Ingebouwde USB-console (testbord C6): niet wachten als er niemand meeleest,
  // anders loopt de firmware vast op haar eigen statusberichten.
  Serial.setTxTimeoutMs(0);
#endif

  // Waakhond: loopt het programma vast, dan herstart de ESP en vallen de relais af.
#if ESP_ARDUINO_VERSION_MAJOR >= 3
  esp_task_wdt_config_t wdt = {.timeout_ms = 15000, .idle_core_mask = 0, .trigger_panic = true};
  esp_task_wdt_reconfigure(&wdt);
#else
  esp_task_wdt_init(15, true);
#endif
  esp_task_wdt_add(NULL);

  loadConfig(cfg);
  appliedHw = cfg.hw;
  Preferences p;
  p.begin("stat", true);
  runBase = p.getULong("run", 0);
  startsBase = p.getULong("starts", 0);
  usage.load(p);
  p.end();
  savedRun = runBase;

  temps.begin();
  tank.begin();
  dht.setup(PIN_DHT, DHTesp::DHT11);
  inThermostat.begin();
  inAutoSwitch.begin();
  inBurnerFault.begin();
  inThermostat.setActiveHigh(cfg.hw.inputsActiveHigh);
  inAutoSwitch.setActiveHigh(cfg.hw.inputsActiveHigh);
  inBurnerFault.setActiveHigh(cfg.hw.inputsActiveHigh);
  net.setApPassword(cfg.apPassword);
  net.begin();
  webBegin();
  mqttBegin();
  appliedMqtt = String(cfg.mqttEnabled) + "|" + cfg.mqttHost + "|" + cfg.mqttPort + "|" + cfg.mqttUser +
                "|" + cfg.mqttPassword;

  Serial.println("\nMazoutketel-sturing gestart. Typ 'help' voor de commando's.");
  if (cfg.hw.shadow) Serial.println("SCHADUWMODUS: de relais worden niet gestuurd.");
}

void loop() {
  esp_task_wdt_reset();
  relays.loop();
  temps.loop();
  tank.loop();
  inThermostat.loop();
  inAutoSwitch.loop();
  inBurnerFault.loop();
  inputNow[0] = inThermostat.active();
  inputNow[1] = inAutoSwitch.active();
  inputNow[2] = inBurnerFault.active();
  consoleLoop();
  net.loop();
  webLoop();
  mqttLoop();

  uint32_t now = millis();
  if (now - lastDht >= 5000) {
    lastDht = now;
    TempAndHumidity v = dht.getTempAndHumidity();
    if (dht.getStatus() == DHTesp::ERROR_NONE) {
      roomTemp = v.temperature;
      roomHumidity = v.humidity;
    }
  }
  if (now - lastTick >= 1000) {
    lastTick = now;
    tick();
  }
  if (now - lastHistory >= 60000) {
    lastHistory = now;
    if (!sim.active) history.add(live.boiler, live.dhw, live.outdoor, historyFlags(lastOut));
  }
  if (now - lastStatSave >= 30UL * 60UL * 1000UL) {
    lastStatSave = now;
    saveStats();
  }
  if (now - lastStatus >= 60000) {
    lastStatus = now;
    printStatus();
  }
}
#else
int main() { return 0; }
#endif
