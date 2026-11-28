// Koppeling met Home Assistant via MQTT, met automatische ontdekking.
//
// Onderwerpen (met <id> = mazoutketel_xxxxxx, uit het MAC-adres):
//   <id>/status        online / offline (ook als laatste wil bij wegvallen)
//   <id>/state         alle waarden als JSON, om de 10 s en bij elke verandering
//   <id>/set/<naam>    opdrachten van Home Assistant
//
// Via MQTT kan alleen wat een gebruiker dagelijks nodig heeft. Schaduwmodus,
// relaiskanalen en veiligheidsgrenzen zijn hier bewust niet bereikbaar.
#ifdef ARDUINO
#include <ArduinoJson.h>
#include <PubSubClient.h>
#include <WiFi.h>

#include "App.h"

using namespace control;

namespace {

enum Kind : uint8_t { Sensor, Binary, Select, Switch, Number };

struct Entity {
  Kind kind;
  const char* id;
  const char* name;
  const char* key;         // sleutel in de JSON van <id>/state
  const char* unit;
  const char* deviceClass;
  const char* stateClass;
  bool diagnostic;
};

const Entity kEntities[] = {
    {Sensor, "ketel", "Ketel", "boiler", "°C", "temperature", "measurement", false},
    {Sensor, "buffervat", "Buffervat", "dhw", "°C", "temperature", "measurement", false},
    {Sensor, "aanvoer", "Aanvoer", "flow", "°C", "temperature", "measurement", false},
    {Sensor, "retour", "Retour", "ret", "°C", "temperature", "measurement", false},
    {Sensor, "buiten", "Buiten", "outdoor", "°C", "temperature", "measurement", false},
    {Sensor, "stookruimte", "Stookruimte", "room", "°C", "temperature", "measurement", false},
    {Sensor, "stookruimte_vocht", "Stookruimte vocht", "humidity", "%", "humidity", "measurement", false},
    {Sensor, "keteldoel", "Keteldoel", "target", "°C", "temperature", "measurement", false},
    {Sensor, "tank_liter", "Tankinhoud", "tankL", "L", "volume_storage", "measurement", false},
    {Sensor, "tank_procent", "Tankniveau", "tankPct", "%", nullptr, "measurement", false},
    {Sensor, "brander_uren", "Branderuren", "runH", "h", "duration", "total_increasing", false},
    {Sensor, "brander_starts", "Branderstarts", "starts", nullptr, nullptr, "total_increasing", false},
    {Sensor, "verbruik", "Geschat verbruik", "liters", "L", "volume", "total_increasing", false},
    {Sensor, "verbruik_vandaag", "Verbruik vandaag", "litersToday", "L", "volume", "total_increasing", false},
    {Sensor, "kost", "Geschatte kost", "cost", "EUR", "monetary", "total", false},
    {Sensor, "kost_vandaag", "Kost vandaag", "costToday", "EUR", "monetary", "total", false},
    {Sensor, "toestand", "Toestand", "state", nullptr, nullptr, nullptr, false},
    {Sensor, "storingen", "Storingen", "faults", nullptr, nullptr, nullptr, false},
    {Sensor, "wifi", "Wifi-signaal", "rssi", "dBm", "signal_strength", "measurement", true},
    {Binary, "brander", "Brander", "burner", nullptr, "running", nullptr, false},
    {Binary, "cv_pomp", "CV-pomp", "chPump", nullptr, "running", nullptr, false},
    {Binary, "boilerpomp", "Boilerpomp", "dhwPump", nullptr, "running", nullptr, false},
    {Binary, "storing", "Storing", "fault", nullptr, "problem", nullptr, false},
    {Binary, "tank_laag", "Tank bijna leeg", "tankLow", nullptr, "problem", nullptr, false},
    {Binary, "zomerstand", "Zomerstand", "summer", nullptr, nullptr, nullptr, false},
    {Select, "stand", "Stand", "mode", nullptr, nullptr, nullptr, false},
    {Switch, "warm_water", "Warm water", "dhwEnabled", nullptr, nullptr, nullptr, false},
    {Switch, "cv_vraag", "CV-vraag", "demand", nullptr, nullptr, nullptr, false},
    {Number, "warm_water_temperatuur", "Warm water temperatuur", "dhwSetpoint", "°C", "temperature", nullptr, false},
    {Number, "stooklijn_verschuiving", "Stooklijn verschuiving", "curveShift", "°C", nullptr, nullptr, false},
    {Number, "uitschakelgrens", "Uitschakelgrens buitentemperatuur", "summerTemp", "°C", "temperature", nullptr, false},
    {Number, "prijs_per_liter", "Prijs per liter", "price", "EUR/L", nullptr, nullptr, false},
    {Select, "stooklijn_vorm", "Stooklijn vorm", "curveType", nullptr, nullptr, nullptr, false},
    {Sensor, "verbruik_maand", "Verbruik deze maand", "litersMonth", "L", "volume", "total_increasing", false},
    {Sensor, "kost_maand", "Kost deze maand", "costMonth", "EUR", "monetary", "total", false},
    {Sensor, "tank_waarde", "Waarde tankinhoud", "tankValue", "EUR", "monetary", nullptr, false},
    // Uitleg in gewone taal: wat de sturing doet en waar de warmtevraag vandaan komt.
    {Sensor, "uitleg", "Uitleg", "why", nullptr, nullptr, nullptr, false},
    {Sensor, "verwarming_status", "Verwarming", "chWhy", nullptr, nullptr, nullptr, false},
    {Sensor, "warm_water_status", "Warm water status", "dhwWhy", nullptr, nullptr, nullptr, false},
};
const int kEntityCount = sizeof(kEntities) / sizeof(kEntities[0]);

const char* const kComponent[] = {"sensor", "binary_sensor", "select", "switch", "number"};
const char* const kModeLabel[] = {"Uit", "Alleen warm water", "Automatisch"};
const char* const kCurveLabel[] = {"Handmatig", "Lineair", "Niet-lineair"};
const char* const kStateLabel[] = {"Uit",     "Manueel", "Stand-by",         "Warm water laden",
                                   "Verwarmen", "Nadraai", "Vorstbeveiliging", "Storing"};

WiFiClient wifiClient;
PubSubClient mqtt(wifiClient);
String nodeId;
String host;                // eigen kopie: PubSubClient bewaart alleen de pointer
bool haOnline = true;
bool demand = false;
bool demandKnown = false;
bool attempted = false;
bool forceState = false;
uint32_t lastAttempt = 0;
uint32_t lastState = 0;
uint32_t lastSignature = 0;
int discoveryIndex = -1;    // -1 = ontdekking volledig verstuurd

String topic(const char* suffix) { return nodeId + "/" + suffix; }

float round1(float v) { return isnan(v) ? NAN : roundf(v * 10.0f) / 10.0f; }

void publishDiscovery(int i) {
  const Entity& e = kEntities[i];
  JsonDocument d;
  d["name"] = e.name;
  d["unique_id"] = nodeId + "_" + e.id;
  d["object_id"] = String("mazoutketel_") + e.id;
  d["state_topic"] = topic("state");
  d["availability_topic"] = topic("status");
  if (e.unit) d["unit_of_measurement"] = e.unit;
  if (e.deviceClass) d["device_class"] = e.deviceClass;
  if (e.stateClass) d["state_class"] = e.stateClass;
  if (e.diagnostic) d["entity_category"] = "diagnostic";

  if (e.kind == Binary || e.kind == Switch) {
    d["value_template"] = String("{{ 'ON' if value_json.") + e.key + " else 'OFF' }}";
  } else {
    d["value_template"] = String("{{ value_json.") + e.key + " }}";
  }
  if (e.kind == Select || e.kind == Switch || e.kind == Number) {
    d["command_topic"] = topic("set/") + e.id;
  }
  if (e.kind == Select) {
    JsonArray options = d["options"].to<JsonArray>();
    if (!strcmp(e.id, "stooklijn_vorm")) {
      for (const char* label : kCurveLabel) options.add(label);
    } else {
      for (const char* label : kModeLabel) options.add(label);
    }
  }
  if (!strcmp(e.id, "cv_vraag")) {
    d["retain"] = true;  // de broker bewaart de laatste vraag, ook over een herstart van de ESP
    d["icon"] = "mdi:radiator";
  }
  if (!strcmp(e.id, "warm_water_temperatuur")) {
    d["min"] = 40;
    d["max"] = 65;
    d["step"] = 1;
    d["mode"] = "box";
  }
  if (!strcmp(e.id, "uitschakelgrens")) {
    d["min"] = 10;
    d["max"] = 30;
    d["step"] = 0.5;
    d["mode"] = "box";
  }
  if (!strcmp(e.id, "prijs_per_liter")) {
    d["min"] = 0;
    d["max"] = 3;
    d["step"] = 0.01;
    d["mode"] = "box";
  }
  if (!strcmp(e.id, "stooklijn_verschuiving")) {
    d["min"] = -15;
    d["max"] = 15;
    d["step"] = 0.5;
    d["mode"] = "box";
  }

  JsonObject dev = d["device"].to<JsonObject>();
  dev["identifiers"][0] = nodeId;
  dev["name"] = cfg.name;
  dev["manufacturer"] = "Zelfbouw";
  dev["model"] = "ESP32 mazoutketel-sturing";
  dev["configuration_url"] = String("http://") + net.ip();

  String payload;
  serializeJson(d, payload);
  String t = String("homeassistant/") + kComponent[e.kind] + "/" + nodeId + "/" + e.id + "/config";
  mqtt.publish(t.c_str(), payload.c_str(), true);
}

String faultText(uint16_t f) {
  const uint8_t u = live.unstable;
  if (!f && !u) return "Geen";
  String s;
  auto add = [&s](const char* t) {
    if (s.length()) s += ", ";
    s += t;
  };
  if (f & FaultNoHeatRise) add("ketel warmt niet op, brander vergrendeld");
  if (f & FaultBoilerMismatch) add("ketelsensor klopt niet met de aanvoer, brander geblokkeerd");
  if (f & FaultBoilerUnstable) add("ketelsensor onbetrouwbaar, brander geblokkeerd");
  if (f & FaultBoilerSensor) add("ketelsensor");
  if (u & UnstableDhw) add("sensor buffervat onbetrouwbaar");
  else if (f & FaultDhwSensor) add("sensor buffervat");
  if (u & UnstableOutdoor) add("buitensensor onbetrouwbaar");
  else if (f & FaultOutdoorSensor) add("buitensensor");
  if (u & UnstableFlow) add("aanvoersensor onbetrouwbaar");
  if (f & FaultBurnerLockout) add("branderstoring");
  if (f & FaultOverheat) add("oververhitting");
  if (f & FaultDemandFallback) add("CV-vraag op reservebron");
  if (f & FaultDhwTimeout) add("laadtijd buffervat overschreden");
  return s;
}

void publishState() {
  JsonDocument d;
  d["boiler"] = round1(live.boiler);
  d["dhw"] = round1(live.dhw);
  d["flow"] = round1(live.flow);
  d["ret"] = round1(live.ret);
  d["outdoor"] = round1(live.outdoor);
  d["room"] = round1(roomTemp);
  d["humidity"] = round1(roomHumidity);
  d["target"] = round1(lastOut.boilerTarget);

  float dist = live.tankDistance;
  float frac = NAN;
  if (cfg.settings.tank.sensor == TankSensor::Ultrasonic && !isnan(dist)) {
    frac = tankFillFraction(cfg.settings.tank, tankLevelFromDistance(cfg.settings.tank, dist));
  }
  d["tankL"] = isnan(frac) ? NAN : roundf(frac * cfg.settings.tank.capacityLiters);
  d["tankPct"] = isnan(frac) ? NAN : roundf(frac * 100.0f);
  d["tankLow"] = !isnan(frac) && frac * 100.0f < cfg.settings.tank.lowWarningPct;
  d["tankValue"] = isnan(frac) ? NAN : roundf(frac * cfg.settings.tank.capacityLiters * cfg.pricePerLiter * 100.0f) / 100.0f;

  uint32_t run = burnerRunTotal();
  d["runH"] = roundf(run / 36.0f) / 100.0f;
  d["starts"] = burnerStartsTotal();
  float liters = burnerLitersUsed(run, cfg.nozzleLph);
  float litersToday = burnerLitersUsed(usage.day.current(run), cfg.nozzleLph);
  d["liters"] = round1(liters);
  d["litersToday"] = round1(litersToday);
  d["cost"] = roundf(liters * cfg.pricePerLiter * 100.0f) / 100.0f;
  d["costToday"] = roundf(litersToday * cfg.pricePerLiter * 100.0f) / 100.0f;
  float litersMonth = burnerLitersUsed(usage.month.current(run), cfg.nozzleLph);
  d["litersMonth"] = round1(litersMonth);
  d["costMonth"] = roundf(litersMonth * cfg.pricePerLiter * 100.0f) / 100.0f;
  d["price"] = cfg.pricePerLiter;
  d["summerTemp"] = cfg.settings.summerOutdoorTemp;
  d["curveType"] = kCurveLabel[(uint8_t)cfg.settings.curve.type];
  d["state"] = sim.active ? String("Simulatie: ") + kStateLabel[(uint8_t)lastOut.state] : String(kStateLabel[(uint8_t)lastOut.state]);
  d["faults"] = faultText(lastOut.faults);
  d["fault"] = lastOut.faults != 0 || live.unstable != 0;
  d["rssi"] = WiFi.RSSI();
  d["burner"] = lastOut.burner;
  d["chPump"] = lastOut.chPump;
  d["dhwPump"] = lastOut.dhwPump;
  d["summer"] = lastOut.summer;
  d["mode"] = kModeLabel[(uint8_t)cfg.settings.mode];
  d["dhwEnabled"] = cfg.settings.dhw.enabled;
  d["dhwSetpoint"] = cfg.settings.dhw.setpoint;
  d["curveShift"] = cfg.settings.curve.shift;
  d["demand"] = demand;
  d["why"] = explainActivity();
  d["chWhy"] = explainChDemand();
  d["dhwWhy"] = explainDhwDemand();

  String payload;
  serializeJson(d, payload);
  mqtt.publish(topic("state").c_str(), payload.c_str(), false);
}

void onMessage(char* rawTopic, uint8_t* payload, unsigned int length) {
  String t(rawTopic);
  String v;
  for (unsigned int i = 0; i < length && i < 64; i++) v += (char)payload[i];

  if (t == "homeassistant/status") {
    haOnline = v == "online";
    if (haOnline) discoveryIndex = 0;  // Home Assistant is herstart: alles opnieuw aanmelden
    return;
  }

  String prefix = topic("set/");
  if (!t.startsWith(prefix)) return;
  String cmd = t.substring(prefix.length());
  forceState = true;

  if (cmd == "cv_vraag") {
    demand = v == "ON";
    demandKnown = true;
    return;
  }
  if (cmd == "stand") {
    for (uint8_t i = 0; i < 3; i++) {
      if (v == kModeLabel[i]) cfg.settings.mode = (Mode)i;
    }
  } else if (cmd == "warm_water") {
    cfg.settings.dhw.enabled = v == "ON";
  } else if (cmd == "warm_water_temperatuur") {
    cfg.settings.dhw.setpoint = v.toFloat();
  } else if (cmd == "uitschakelgrens") {
    cfg.settings.summerOutdoorTemp = v.toFloat();
  } else if (cmd == "prijs_per_liter") {
    cfg.pricePerLiter = constrain(v.toFloat(), 0.0f, 10.0f);
  } else if (cmd == "stooklijn_vorm") {
    for (uint8_t i = 0; i < 3; i++) {
      if (v == kCurveLabel[i]) cfg.settings.curve.type = (CurveType)i;
    }
  } else if (cmd == "stooklijn_verschuiving") {
    cfg.settings.curve.shift = v.toFloat();
  } else {
    return;
  }
  sanitize(cfg.settings);  // zelfde grenzen als in de webinterface
  applyConfigChange();
}

void connect() {
  host = cfg.mqttHost;
  mqtt.setServer(host.c_str(), cfg.mqttPort);
  String will = topic("status");
  bool ok = cfg.mqttUser.length()
                ? mqtt.connect(nodeId.c_str(), cfg.mqttUser.c_str(), cfg.mqttPassword.c_str(), will.c_str(),
                               0, true, "offline")
                : mqtt.connect(nodeId.c_str(), will.c_str(), 0, true, "offline");
  if (!ok) return;
  mqtt.publish(will.c_str(), "online", true);
  mqtt.subscribe((topic("set/") + "#").c_str());
  mqtt.subscribe("homeassistant/status");
  haOnline = true;       // tot Home Assistant zich afmeldt
  discoveryIndex = 0;
  Serial.println("MQTT: verbonden met de broker.");
}

}  // namespace

void mqttBegin() {
  uint8_t mac[6];
  WiFi.macAddress(mac);
  char id[24];
  snprintf(id, sizeof(id), "mazoutketel_%02x%02x%02x", mac[3], mac[4], mac[5]);
  nodeId = id;
  mqtt.setBufferSize(1792);  // de toestand is één JSON-bericht van ruim 1 kB
  mqtt.setSocketTimeout(2);
  mqtt.setKeepAlive(30);
  mqtt.setCallback(onMessage);
  wifiClient.setTimeout(2000);
}

void mqttConfigChanged() {
  if (mqtt.connected()) {
    mqtt.publish(topic("status").c_str(), "offline", true);
    mqtt.disconnect();
  }
  attempted = false;
}

bool mqttConnected() { return mqtt.connected(); }
bool mqttHaAlive() { return mqtt.connected() && haOnline; }
bool mqttDemandKnown() { return demandKnown; }
bool mqttDemand() { return demand; }

void mqttLoop() {
  if (!cfg.mqttEnabled || cfg.mqttHost.length() == 0 || !net.connected()) {
    if (mqtt.connected()) mqtt.disconnect();
    return;
  }
  uint32_t now = millis();
  if (!mqtt.connected()) {
    if (attempted && now - lastAttempt < 30000) return;  // elke 30 s opnieuw proberen
    attempted = true;
    lastAttempt = now;
    connect();
    return;
  }
  mqtt.loop();

  // Ontdekking gespreid versturen, één entiteit per doorloop.
  if (discoveryIndex >= 0) {
    publishDiscovery(discoveryIndex++);
    if (discoveryIndex >= kEntityCount) {
      discoveryIndex = -1;
      forceState = true;
    }
    return;
  }

  // Alles wat meteen in Home Assistant zichtbaar moet zijn; de rest volgt om de 10 seconden.
  uint32_t signature = (uint32_t)lastOut.state | (lastOut.burner << 4) | (lastOut.chPump << 5) |
                       (lastOut.dhwPump << 6) | ((uint32_t)lastOut.faults << 8) |
                       ((uint32_t)cfg.settings.mode << 20) | ((uint32_t)demand << 23) |
                       ((uint32_t)lastOut.chRequest << 24) | ((uint32_t)lastOut.chBlock << 25) |
                       ((uint32_t)lastOut.demandSource << 28);
  signature ^= (uint32_t)live.unstable * 0x9E3779B1u;  // ook een sensor die begint te springen meteen melden
  if (forceState || signature != lastSignature || now - lastState >= 10000) {
    forceState = false;
    lastSignature = signature;
    lastState = now;
    publishState();
  }
}
#endif
