#pragma once
#include <Arduino.h>
#include <ArduinoJson.h>
#include <Preferences.h>

#include "Controller.h"
#include "Presets.h"
#include "Sanitize.h"
#include "Schedule.h"
#include "hal/HwConfig.h"
#include "hal/Relays.h"

// Alle instellingen van de sturing, met omzetting van en naar JSON.
// De JSON-vorm is ook wat de webinterface leest en schrijft (/api/config).
struct AppConfig {
  control::Settings settings;
  control::WeekSchedule dhwSchedule;  // leeg = altijd comforttemperatuur
  control::WeekSchedule chSchedule;
  uint8_t legionellaDay = 6;          // 0 = maandag ... 6 = zondag
  uint16_t legionellaStartMin = 180;  // 03:00, venster van 3 uur
  float nozzleLph = 2.0f;             // sproeierdebiet in liter per uur
  float pricePerLiter = 1.0f;         // mazoutprijs in euro per liter
  HwConfig hw;
  String name = "Mazoutketel";
  String password;                    // leeg = geen wachtwoord op de interface
  String apPassword;                  // nood-hotspot; leeg = het standaardwachtwoord
  bool mqttEnabled = false;           // koppeling met Home Assistant
  String mqttHost;
  uint16_t mqttPort = 1883;
  String mqttUser;
  String mqttPassword;
};

namespace cfgjson {

static const char* const kMode[] = {"off", "dhw", "auto"};
static const char* const kCurveType[] = {"manual", "linear", "nonlinear"};
static const char* const kSource[] = {"ha", "room", "thermostat"};
static const char* const kFallback[] = {"thermostat", "room", "on", "off"};
static const char* const kTankSensor[] = {"none", "ultrasonic", "hydrostatic"};
static const char* const kTankShape[] = {"rect", "cyl", "table"};

template <typename E, size_t N>
inline void readEnum(JsonVariantConst v, const char* const (&names)[N], E& out) {
  const char* s = v | (const char*)nullptr;
  if (!s) return;
  for (size_t i = 0; i < N; i++) {
    if (!strcmp(s, names[i])) out = (E)i;
  }
}

inline void scheduleToJson(const control::WeekSchedule& w, JsonArray a) {
  for (uint8_t i = 0; i < w.count; i++) {
    JsonObject b = a.add<JsonObject>();
    b["days"] = w.blocks[i].daysMask;
    b["start"] = w.blocks[i].startMin;
    b["end"] = w.blocks[i].endMin;
  }
}

inline void scheduleFromJson(JsonVariantConst v, control::WeekSchedule& w) {
  if (!v.is<JsonArrayConst>()) return;
  w.count = 0;
  for (JsonObjectConst b : v.as<JsonArrayConst>()) {
    uint8_t days = (uint8_t)((b["days"] | 0) & 0x7F);
    uint16_t start = (uint16_t)constrain((int)(b["start"] | 0), 0, 1439);
    uint16_t end = (uint16_t)constrain((int)(b["end"] | 0), 0, 1440);
    if (days != 0 && start != end) w.add(days, start, end);
  }
}

}  // namespace cfgjson

inline void configToJson(const AppConfig& c, JsonObject o) {
  using namespace cfgjson;
  const control::Settings& s = c.settings;
  o["mode"] = kMode[(uint8_t)s.mode];

  JsonObject cu = o["curve"].to<JsonObject>();
  cu["type"] = kCurveType[(uint8_t)s.curve.type];
  cu["slope"] = s.curve.slope;
  cu["level"] = s.curve.level;
  cu["heatLimit"] = s.curve.heatLimit;
  cu["designOutdoor"] = s.curve.designOutdoor;
  cu["exponent"] = s.curve.exponent;
  cu["outdoorCold"] = s.curve.outdoorCold;
  cu["targetCold"] = s.curve.targetCold;
  cu["outdoorWarm"] = s.curve.outdoorWarm;
  cu["targetWarm"] = s.curve.targetWarm;
  cu["shift"] = s.curve.shift;
  cu["minTarget"] = s.curve.minTarget;
  cu["maxTarget"] = s.curve.maxTarget;

  JsonObject bu = o["burner"].to<JsonObject>();
  bu["hysteresis"] = s.burner.hysteresis;
  bu["maxTemp"] = s.burner.maxTemp;
  bu["minOn"] = s.burner.minOn;
  bu["minOff"] = s.burner.minOff;
  bu["nozzleLph"] = c.nozzleLph;

  JsonObject dh = o["dhw"].to<JsonObject>();
  dh["enabled"] = s.dhw.enabled;
  dh["setpoint"] = s.dhw.setpoint;
  dh["ecoSetpoint"] = s.dhw.ecoSetpoint;
  dh["hysteresis"] = s.dhw.hysteresis;
  dh["boilerBoost"] = s.dhw.boilerBoost;
  dh["priority"] = s.dhw.priority;
  dh["maxChargeMin"] = s.dhw.maxChargeTime / 60;
  dh["legionellaEnabled"] = s.dhw.legionellaEnabled;
  dh["legionellaTemp"] = s.dhw.legionellaTemp;
  dh["legionellaDay"] = c.legionellaDay;
  dh["legionellaStart"] = c.legionellaStartMin;
  scheduleToJson(c.dhwSchedule, dh["schedule"].to<JsonArray>());

  JsonObject he = o["heating"].to<JsonObject>();
  he["source"] = kSource[(uint8_t)s.demand.mode];
  he["fallback"] = kFallback[(uint8_t)s.demand.fallback];
  he["haTimeout"] = s.demand.haTimeout;
  he["comfortTemp"] = s.demand.comfortTemp;
  he["ecoTemp"] = s.demand.ecoTemp;
  he["roomHysteresis"] = s.demand.roomHysteresis;
  he["summerTemp"] = s.summerOutdoorTemp;
  he["pumpReleaseTemp"] = s.chPumpReleaseTemp;
  he["postRun"] = s.postRun;
  scheduleToJson(c.chSchedule, he["schedule"].to<JsonArray>());

  JsonObject ta = o["tank"].to<JsonObject>();
  ta["sensor"] = kTankSensor[(uint8_t)s.tank.sensor];
  ta["shape"] = kTankShape[(uint8_t)s.tank.shape];
  ta["capacity"] = s.tank.capacityLiters;
  ta["height"] = s.tank.heightCm;
  ta["sensorOffset"] = s.tank.sensorOffsetCm;
  ta["lowWarningPct"] = s.tank.lowWarningPct;
  ta["probeRange"] = s.tank.probeRangeCm;
  ta["probeOffset"] = s.tank.probeOffsetCm;
  ta["density"] = s.tank.fuelDensity;
  ta["price"] = c.pricePerLiter;
  JsonArray tb = ta["table"].to<JsonArray>();
  for (uint8_t i = 0; i < s.tank.tableCount; i++) {
    JsonObject pt = tb.add<JsonObject>();
    pt["cm"] = s.tank.table[i].cm;
    pt["l"] = s.tank.table[i].liters;
  }

  JsonObject hw = o["hw"].to<JsonObject>();
  hw["shadow"] = c.hw.shadow;
  hw["simulation"] = c.hw.simulation;
  hw["thermostatInput"] = c.hw.thermostatInput;
  hw["autoSwitchInput"] = c.hw.autoSwitchInput;
  hw["faultInput"] = c.hw.faultInput;
  hw["inputsActiveHigh"] = c.hw.inputsActiveHigh;
  hw["burnerRelay"] = c.hw.burnerRelay + 1;
  hw["chPumpRelay"] = c.hw.chPumpRelay + 1;
  hw["dhwPumpRelay"] = c.hw.dhwPumpRelay + 1;

  JsonObject sy = o["system"].to<JsonObject>();
  sy["name"] = c.name;
  sy["hasPassword"] = c.password.length() > 0;
  sy["hasApPassword"] = c.apPassword.length() > 0;

  JsonObject mq = o["mqtt"].to<JsonObject>();
  mq["enabled"] = c.mqttEnabled;
  mq["host"] = c.mqttHost;
  mq["port"] = c.mqttPort;
  mq["user"] = c.mqttUser;
  mq["hasPassword"] = c.mqttPassword.length() > 0;
}

// Neemt alleen de sleutels over die aanwezig zijn; de rest blijft ongewijzigd.
inline void configFromJson(AppConfig& c, JsonObjectConst o) {
  using namespace cfgjson;
  control::Settings& s = c.settings;
  readEnum(o["mode"], kMode, s.mode);

  JsonObjectConst cu = o["curve"];
  readEnum(cu["type"], kCurveType, s.curve.type);
  s.curve.slope = cu["slope"] | s.curve.slope;
  s.curve.level = cu["level"] | s.curve.level;
  s.curve.heatLimit = cu["heatLimit"] | s.curve.heatLimit;
  s.curve.designOutdoor = cu["designOutdoor"] | s.curve.designOutdoor;
  s.curve.exponent = cu["exponent"] | s.curve.exponent;
  s.curve.outdoorCold = cu["outdoorCold"] | s.curve.outdoorCold;
  s.curve.targetCold = cu["targetCold"] | s.curve.targetCold;
  s.curve.outdoorWarm = cu["outdoorWarm"] | s.curve.outdoorWarm;
  s.curve.targetWarm = cu["targetWarm"] | s.curve.targetWarm;
  s.curve.shift = cu["shift"] | s.curve.shift;
  s.curve.minTarget = cu["minTarget"] | s.curve.minTarget;
  s.curve.maxTarget = cu["maxTarget"] | s.curve.maxTarget;

  JsonObjectConst bu = o["burner"];
  s.burner.hysteresis = bu["hysteresis"] | s.burner.hysteresis;
  s.burner.maxTemp = bu["maxTemp"] | s.burner.maxTemp;
  s.burner.minOn = bu["minOn"] | s.burner.minOn;
  s.burner.minOff = bu["minOff"] | s.burner.minOff;
  c.nozzleLph = constrain((float)(bu["nozzleLph"] | c.nozzleLph), 0.5f, 10.0f);

  JsonObjectConst dh = o["dhw"];
  s.dhw.enabled = dh["enabled"] | s.dhw.enabled;
  s.dhw.setpoint = dh["setpoint"] | s.dhw.setpoint;
  s.dhw.ecoSetpoint = dh["ecoSetpoint"] | s.dhw.ecoSetpoint;
  s.dhw.hysteresis = dh["hysteresis"] | s.dhw.hysteresis;
  s.dhw.boilerBoost = dh["boilerBoost"] | s.dhw.boilerBoost;
  s.dhw.priority = dh["priority"] | s.dhw.priority;
  s.dhw.maxChargeTime = (uint32_t)(dh["maxChargeMin"] | (uint32_t)(s.dhw.maxChargeTime / 60)) * 60;
  s.dhw.legionellaEnabled = dh["legionellaEnabled"] | s.dhw.legionellaEnabled;
  s.dhw.legionellaTemp = dh["legionellaTemp"] | s.dhw.legionellaTemp;
  c.legionellaDay = (uint8_t)constrain((int)(dh["legionellaDay"] | (int)c.legionellaDay), 0, 6);
  c.legionellaStartMin =
      (uint16_t)constrain((int)(dh["legionellaStart"] | (int)c.legionellaStartMin), 0, 1439);
  scheduleFromJson(dh["schedule"], c.dhwSchedule);

  JsonObjectConst he = o["heating"];
  readEnum(he["source"], kSource, s.demand.mode);
  readEnum(he["fallback"], kFallback, s.demand.fallback);
  s.demand.haTimeout = he["haTimeout"] | s.demand.haTimeout;
  s.demand.comfortTemp = he["comfortTemp"] | s.demand.comfortTemp;
  s.demand.ecoTemp = he["ecoTemp"] | s.demand.ecoTemp;
  s.demand.roomHysteresis = he["roomHysteresis"] | s.demand.roomHysteresis;
  s.summerOutdoorTemp = he["summerTemp"] | s.summerOutdoorTemp;
  s.chPumpReleaseTemp = he["pumpReleaseTemp"] | s.chPumpReleaseTemp;
  s.postRun = he["postRun"] | s.postRun;
  scheduleFromJson(he["schedule"], c.chSchedule);

  JsonObjectConst ta = o["tank"];
  readEnum(ta["sensor"], kTankSensor, s.tank.sensor);
  readEnum(ta["shape"], kTankShape, s.tank.shape);
  s.tank.capacityLiters = ta["capacity"] | s.tank.capacityLiters;
  s.tank.heightCm = ta["height"] | s.tank.heightCm;
  s.tank.sensorOffsetCm = ta["sensorOffset"] | s.tank.sensorOffsetCm;
  s.tank.lowWarningPct = ta["lowWarningPct"] | s.tank.lowWarningPct;
  s.tank.probeRangeCm = ta["probeRange"] | s.tank.probeRangeCm;
  s.tank.probeOffsetCm = ta["probeOffset"] | s.tank.probeOffsetCm;
  s.tank.fuelDensity = ta["density"] | s.tank.fuelDensity;
  c.pricePerLiter = constrain((float)(ta["price"] | c.pricePerLiter), 0.0f, 10.0f);
  if (ta["table"].is<JsonArrayConst>()) {
    s.tank.tableCount = 0;
    for (JsonObjectConst pt : ta["table"].as<JsonArrayConst>()) {
      if (s.tank.tableCount >= control::TankSettings::kMaxPoints) break;
      if (!pt["cm"].is<float>() || !pt["l"].is<float>()) continue;
      s.tank.table[s.tank.tableCount++] = control::TankPoint{pt["cm"].as<float>(), pt["l"].as<float>()};
    }
  }

  JsonObjectConst hw = o["hw"];
  c.hw.shadow = hw["shadow"] | c.hw.shadow;
  c.hw.simulation = hw["simulation"] | c.hw.simulation;
  c.hw.thermostatInput = hw["thermostatInput"] | c.hw.thermostatInput;
  c.hw.autoSwitchInput = hw["autoSwitchInput"] | c.hw.autoSwitchInput;
  c.hw.faultInput = hw["faultInput"] | c.hw.faultInput;
  c.hw.inputsActiveHigh = hw["inputsActiveHigh"] | c.hw.inputsActiveHigh;
  const int maxRelay = Relays::kCount;
  c.hw.burnerRelay = (uint8_t)(constrain((int)(hw["burnerRelay"] | (c.hw.burnerRelay + 1)), 1, maxRelay) - 1);
  c.hw.chPumpRelay = (uint8_t)(constrain((int)(hw["chPumpRelay"] | (c.hw.chPumpRelay + 1)), 1, maxRelay) - 1);
  c.hw.dhwPumpRelay = (uint8_t)(constrain((int)(hw["dhwPumpRelay"] | (c.hw.dhwPumpRelay + 1)), 1, maxRelay) - 1);

  JsonObjectConst sy = o["system"];
  const char* name = sy["name"] | (const char*)nullptr;
  if (name && name[0]) c.name = String(name).substring(0, 32);
  const char* pw = sy["password"] | (const char*)nullptr;  // alleen bij wijzigen meegestuurd
  if (pw) c.password = String(pw).substring(0, 32);
  const char* storedPw = sy["storedPassword"] | (const char*)nullptr;  // enkel in de opslag
  if (storedPw) c.password = storedPw;
  // Nood-hotspot: leeg = terug naar de standaard, anders 8 tot 63 tekens (de grenzen van WPA2).
  // Een wachtwoord buiten die grenzen wordt genegeerd.
  const char* apPw = sy["apPassword"] | (const char*)nullptr;
  if (apPw) {
    const size_t n = strlen(apPw);
    if (n == 0 || (n >= 8 && n <= 63)) c.apPassword = apPw;
  }
  const char* storedApPw = sy["storedApPassword"] | (const char*)nullptr;
  if (storedApPw) c.apPassword = storedApPw;

  JsonObjectConst mq = o["mqtt"];
  c.mqttEnabled = mq["enabled"] | c.mqttEnabled;
  const char* host = mq["host"] | (const char*)nullptr;
  if (host) {
    c.mqttHost = String(host).substring(0, 64);
    c.mqttHost.trim();
  }
  c.mqttPort = (uint16_t)constrain((int)(mq["port"] | (int)c.mqttPort), 1, 65535);
  const char* user = mq["user"] | (const char*)nullptr;
  if (user) c.mqttUser = String(user).substring(0, 64);
  const char* mqPw = mq["password"] | (const char*)nullptr;  // alleen bij wijzigen meegestuurd
  if (mqPw) c.mqttPassword = String(mqPw).substring(0, 64);
  const char* mqStored = mq["storedPassword"] | (const char*)nullptr;
  if (mqStored) c.mqttPassword = mqStored;

  control::sanitize(s);
}

// Zet de regeling terug op de fabriekswaarden (Presets.h). Wat bij de installatie hoort blijft
// staan: de tank, de sproeier en de prijs, de bron van de CV-vraag, de relais en de ingangen,
// de naam, de wachtwoorden, wifi en Home Assistant.
inline void resetRegulation(AppConfig& c) {
  control::resetRegulation(c.settings);
  AppConfig d;
  c.dhwSchedule = d.dhwSchedule;
  c.chSchedule = d.chSchedule;
  c.legionellaDay = d.legionellaDay;
  c.legionellaStartMin = d.legionellaStartMin;
}

inline void loadConfig(AppConfig& c) {
  // Een nieuw toestel start met de fabrieksinstellingen; wat bewaard is, komt daar overheen.
  c.settings = control::factorySettings();
  // Standaardwaarden voor deze installatie: tank van 2000 L, 180 cm hoog, ultrasone sensor.
  c.settings.tank.sensor = control::TankSensor::Ultrasonic;
  c.settings.tank.capacityLiters = 2000.0f;
  c.settings.tank.heightCm = 180.0f;

  Preferences p;
  p.begin("cfg", true);
  size_t len = p.getBytesLength("json");
  if (len > 0 && len < 6000) {
    char* buf = (char*)malloc(len + 1);
    if (buf) {
      p.getBytes("json", buf, len);
      buf[len] = 0;
      JsonDocument doc;
      if (!deserializeJson(doc, buf)) configFromJson(c, doc.as<JsonObjectConst>());
      free(buf);
    }
  }
  p.end();
}

inline void saveConfig(const AppConfig& c) {
  JsonDocument doc;
  JsonObject o = doc.to<JsonObject>();
  configToJson(c, o);
  o["system"]["storedPassword"] = c.password;
  o["system"]["storedApPassword"] = c.apPassword;
  o["mqtt"]["storedPassword"] = c.mqttPassword;
  String out;
  serializeJson(doc, out);
  Preferences p;
  p.begin("cfg", false);
  p.putBytes("json", out.c_str(), out.length());
  p.end();
}
