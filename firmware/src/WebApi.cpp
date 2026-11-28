// Webserver: levert de interface en de JSON-API waar ze mee praat.
#ifdef ARDUINO
#include <ArduinoJson.h>
#include <Update.h>
#include <WebServer.h>
#include <esp_task_wdt.h>

#include "App.h"
#include "web_index.h"  // gegenereerd uit web/index.html door tools/embed_web.py

using namespace control;

static WebServer server(80);
static bool restartPending = false;
static uint32_t restartAt = 0;
static bool uploadDenied = false;
static bool wipePending = false;  // bij de geplande herstart eerst alles wissen (fabrieksreset)

static const char* const kStateNames[] = {"off", "manual", "standby", "dhw", "heating", "postrun", "frost", "fault"};
static const char* const kSourceNames[] = {"ha", "room", "thermostat", "on", "none"};
static const char* const kRoleNames[] = {"boiler", "dhw", "flow", "return"};
static const char* const kChBlockNames[] = {nullptr, "modeOff", "dhwOnly", "summer", "dhwPriority"};
static const char* const kDhwReasonNames[] = {nullptr, "comfort", "eco", "legionella"};

static bool authorized() {
  if (cfg.password.length() == 0) return true;
  if (server.authenticate("admin", cfg.password.c_str())) return true;
  server.requestAuthentication(BASIC_AUTH, "Mazoutketel");
  return false;
}

static void sendJson(JsonDocument& doc, int code = 200) {
  String out;
  serializeJson(doc, out);
  server.send(code, "application/json", out);
}

static void sendOk() { server.send(200, "application/json", "{\"ok\":true}"); }
static void sendError(int code, const char* msg) {
  JsonDocument doc;
  doc["ok"] = false;
  doc["error"] = msg;
  sendJson(doc, code);
}

static bool readBody(JsonDocument& doc) {
  if (!server.hasArg("plain") || deserializeJson(doc, server.arg("plain"))) {
    sendError(400, "Ongeldige gegevens");
    return false;
  }
  return true;
}

static void scheduleRestart() {
  restartPending = true;
  restartAt = millis() + 1000;
}

static void handleStatus() {
  if (!authorized()) return;
  JsonDocument doc;
  doc["name"] = cfg.name;
  doc["uptime"] = uptimeSeconds();
  doc["state"] = kStateNames[(uint8_t)lastOut.state];
  doc["shadow"] = cfg.hw.shadow;
  JsonObject sm = doc["sim"].to<JsonObject>();
  sm["active"] = sim.active;
  sm["speed"] = sim.speed;
  sm["outdoor"] = sim.plant.outdoor;
  sm["room"] = sim.plant.room;
  sm["roomSetpoint"] = sim.roomSetpoint;
  sm["tapping"] = sim.now < sim.tapUntil;
  doc["summer"] = lastOut.summer;
  doc["source"] = kSourceNames[(uint8_t)lastOut.demandSource];
  doc["target"] = lastOut.boilerTarget;

  // Uitleg: waarom de sturing doet wat ze doet. Tijden in seconden; 0 = niet van toepassing.
  JsonObject why = doc["why"].to<JsonObject>();
  why["postRunLeft"] = lastOut.postRunLeft;
  why["burnerMinOnLeft"] = lastOut.burnerMinOnLeft;
  why["burnerRestLeft"] = lastOut.burnerRestLeft;
  why["chRequest"] = lastOut.chRequest;
  why["chBlock"] = kChBlockNames[(uint8_t)lastOut.chBlock];
  why["chPumpWaiting"] = lastOut.chPumpWaiting;
  why["dhwCharging"] = lastOut.dhwCharging;
  why["dhwReason"] = kDhwReasonNames[(uint8_t)lastOut.dhwReason];
  why["dhwSetpoint"] = lastOut.dhwSetpoint;

  struct tm t;
  if (getLocalTime(&t, 0)) {
    char buf[20];
    strftime(buf, sizeof(buf), "%Y-%m-%d %H:%M", &t);
    doc["time"] = buf;
  } else {
    doc["time"] = nullptr;
  }

  JsonObject te = doc["temps"].to<JsonObject>();
  te["boiler"] = live.boiler;
  te["dhw"] = live.dhw;
  te["flow"] = live.flow;
  te["return"] = live.ret;
  te["outdoor"] = live.outdoor;
  te["room"] = roomTemp;
  te["humidity"] = roomHumidity;

  JsonObject out = doc["out"].to<JsonObject>();
  out["burner"] = lastOut.burner;
  out["chPump"] = lastOut.chPump;
  out["dhwPump"] = lastOut.dhwPump;
  JsonArray rel = doc["relays"].to<JsonArray>();
  for (uint8_t i = 0; i < Relays::kCount; i++) rel.add(relays.get(i));

  JsonObject inp = doc["inputs"].to<JsonObject>();
  inp["thermostat"] = inputNow[0];
  inp["autoSwitch"] = inputNow[1];
  inp["fault"] = inputNow[2];

  // Een sensor die springt, wordt als "Unstable" gemeld in plaats van als ontbrekend.
  JsonArray faults = doc["faults"].to<JsonArray>();
  if (lastOut.faults & FaultNoHeatRise) faults.add("noHeatRise");
  if (lastOut.faults & FaultBoilerMismatch) faults.add("boilerMismatch");
  if (lastOut.faults & FaultBoilerUnstable) faults.add("boilerUnstable");
  if (lastOut.faults & FaultBoilerSensor) faults.add("boilerSensor");
  if (live.unstable & UnstableDhw) faults.add("dhwUnstable");
  else if (lastOut.faults & FaultDhwSensor) faults.add("dhwSensor");
  if (live.unstable & UnstableOutdoor) faults.add("outdoorUnstable");
  else if (lastOut.faults & FaultOutdoorSensor) faults.add("outdoorSensor");
  if (live.unstable & UnstableFlow) faults.add("flowUnstable");
  if (lastOut.faults & FaultBurnerLockout) faults.add("burnerLockout");
  if (lastOut.faults & FaultOverheat) faults.add("overheat");
  if (lastOut.faults & FaultDemandFallback) faults.add("demandFallback");
  if (lastOut.faults & FaultDhwTimeout) faults.add("dhwTimeout");

  JsonObject ta = doc["tank"].to<JsonObject>();
  float dist = live.tankDistance;
  float level = isnan(dist) ? NAN : tankLevelFromDistance(cfg.settings.tank, dist);
  float frac = tankFillFraction(cfg.settings.tank, level);
  ta["distance"] = dist;
  ta["level"] = level;
  ta["liters"] = isnan(frac) ? NAN : frac * cfg.settings.tank.capacityLiters;
  ta["pct"] = isnan(frac) ? NAN : frac * 100.0f;
  ta["low"] = !isnan(frac) && frac * 100.0f < cfg.settings.tank.lowWarningPct;
  if (cfg.settings.tank.sensor != TankSensor::Ultrasonic) ta["liters"] = NAN;

  JsonObject bu = doc["burner"].to<JsonObject>();
  bu["starts"] = burnerStartsTotal();
  bu["runSeconds"] = burnerRunTotal();
  bu["liters"] = burnerLitersUsed(burnerRunTotal(), cfg.nozzleLph);

  // Geschat verbruik in liter per periode; de interface rekent om naar euro.
  uint32_t total = burnerRunTotal();
  JsonObject us = doc["usage"].to<JsonObject>();
  us["today"] = burnerLitersUsed(usage.day.current(total), cfg.nozzleLph);
  us["yesterday"] = burnerLitersUsed(usage.day.prevRun, cfg.nozzleLph);
  us["month"] = burnerLitersUsed(usage.month.current(total), cfg.nozzleLph);
  us["lastMonth"] = burnerLitersUsed(usage.month.prevRun, cfg.nozzleLph);
  us["year"] = burnerLitersUsed(usage.year.current(total), cfg.nozzleLph);
  us["lastYear"] = burnerLitersUsed(usage.year.prevRun, cfg.nozzleLph);
  us["total"] = burnerLitersUsed(total, cfg.nozzleLph);
  us["price"] = cfg.pricePerLiter;
  us["clock"] = Net::timeSynced();

  JsonObject wifi = doc["wifi"].to<JsonObject>();
  wifi["connected"] = net.connected();
  wifi["ssid"] = net.ssid();
  wifi["ip"] = net.ip();
  wifi["rssi"] = net.connected() ? WiFi.RSSI() : 0;
  wifi["ap"] = net.apActive();
  wifi["setup"] = net.setupMode();

  JsonObject mq = doc["mqtt"].to<JsonObject>();
  mq["enabled"] = cfg.mqttEnabled;
  mq["connected"] = mqttConnected();
  mq["haOnline"] = mqttHaAlive();
  mq["demandKnown"] = mqttDemandKnown();
  mq["demand"] = mqttDemand();
  sendJson(doc);
}

static void handleGetConfig() {
  if (!authorized()) return;
  JsonDocument doc;
  configToJson(cfg, doc.to<JsonObject>());
  sendJson(doc);
}

static void handlePostConfig() {
  if (!authorized()) return;
  JsonDocument body;
  if (!readBody(body)) return;
  configFromJson(cfg, body.as<JsonObjectConst>());
  applyConfigChange();
  handleGetConfig();
}

static void handleHistory() {
  if (!authorized()) return;
  server.setContentLength(CONTENT_LENGTH_UNKNOWN);
  server.send(200, "application/json", "");
  String chunk = "{\"interval\":60";
  const uint16_t n = history.count();
  const char* const names[] = {"boiler", "dhw", "outdoor", "flags"};
  for (uint8_t series = 0; series < 4; series++) {
    chunk += ",\"";
    chunk += names[series];
    chunk += "\":[";
    for (uint16_t i = 0; i < n; i++) {
      const History::Sample& s = history.at(i);
      if (i) chunk += ',';
      if (series == 3) {
        chunk += s.flags;
      } else {
        int16_t v = series == 0 ? s.boiler : series == 1 ? s.dhw : s.outdoor;
        if (v == History::kNone) chunk += "null";
        else chunk += String(v / 10.0f, 1);
      }
      if (chunk.length() > 1200) {
        server.sendContent(chunk);
        chunk = "";
      }
    }
    chunk += ']';
  }
  chunk += '}';
  server.sendContent(chunk);
  server.sendContent("");
}

static void handleSensors() {
  if (!authorized()) return;
  JsonDocument doc;
  JsonArray list = doc["sensors"].to<JsonArray>();
  uint8_t n = temps.scan();
  for (uint8_t i = 0; i < n; i++) {
    DeviceAddress a;
    if (!temps.addressAt(i, a)) continue;
    char hex[17];
    for (uint8_t b = 0; b < 8; b++) sprintf(hex + b * 2, "%02X", a[b]);
    JsonObject s = list.add<JsonObject>();
    s["index"] = i;
    s["address"] = hex;
    float t = temps.tempOf(a);
    s["temp"] = (t > -55.0f && t < 125.0f) ? t : NAN;
    int role = temps.roleOf(a);
    if (role >= 0) s["role"] = kRoleNames[role];
    else s["role"] = nullptr;
  }
  sendJson(doc);
}

static void handleAssign() {
  if (!authorized()) return;
  JsonDocument body;
  if (!readBody(body)) return;
  const char* role = body["role"] | "";
  int index = body["index"] | -1;
  for (uint8_t r = 0; r < TempSensors::RoleCount; r++) {
    if (!strcmp(role, kRoleNames[r]) && index >= 0 && temps.assign((TempSensors::Role)r, (uint8_t)index)) {
      sendOk();
      return;
    }
  }
  sendError(400, "Onbekende rol of sensor");
}

static void handleRelayTest() {
  if (!authorized()) return;
  JsonDocument body;
  if (!readBody(body)) return;
  int channel = body["channel"] | 0;
  if (!cfg.hw.shadow) {
    sendError(409, "Testen kan alleen in schaduwmodus");
  } else if (channel < 1 || channel > Relays::kCount) {
    sendError(400, "Onbekend relais");
  } else {
    relays.pulse((uint8_t)(channel - 1), 2000);
    sendOk();
  }
}

static void handleWifi() {
  if (!authorized()) return;
  JsonDocument body;
  if (!readBody(body)) return;
  const char* ssid = body["ssid"] | "";
  const char* pass = body["password"] | "";
  if (strlen(ssid) == 0 || strlen(ssid) > 32 || strlen(pass) > 64) {
    sendError(400, "Ongeldige netwerknaam of wachtwoord");
    return;
  }
  net.setCredentials(ssid, pass);
  sendOk();
  scheduleRestart();
}

// Eenvoudige instelpagina voor de eerste setup; opent vanzelf via het captive portal.
static const char kSetupPage[] PROGMEM = R"HTML(<!doctype html><html lang="nl"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1"><title>Mazoutketel instellen</title>
<style>body{font:16px/1.45 system-ui,sans-serif;margin:0;background:#f3f2ef;color:#0b0b0b}
main{max-width:420px;margin:0 auto;padding:24px 18px}h1{font-size:21px;margin:0 0 6px}p{color:#52514e;margin:0 0 18px}
label{display:block;font-size:14px;color:#52514e;margin:14px 0 4px}
select,input,button{font:inherit;width:100%;box-sizing:border-box;padding:11px;border-radius:9px;border:1px solid #cfcdc6;background:#fff;color:#0b0b0b}
button{background:#b4501f;color:#fff;border-color:#b4501f;font-weight:600;margin-top:20px}
button.sec{background:#fff;color:#0b0b0b;border-color:#cfcdc6;margin-top:10px}
#msg{margin-top:16px;font-weight:600}a{color:#b4501f}
@media(prefers-color-scheme:dark){body{background:#111110;color:#f0efec}p,label{color:#c3c2b7}
select,input,button.sec{background:#1a1a19;color:#f0efec;border-color:#33322f}}</style></head><body><main>
<h1>Mazoutketel instellen</h1><p>Kies het wifi-netwerk waarmee de sturing moet verbinden.</p>
<label for="net">Netwerk</label><select id="net"><option value="">Zoeken…</option></select>
<label for="ssid">Of typ de netwerknaam</label><input id="ssid" maxlength="32" autocapitalize="none" autocomplete="off">
<label for="pw">Wachtwoord</label><input id="pw" type="password" maxlength="64">
<button id="go">Verbinden</button><button class="sec" id="scan">Opnieuw zoeken</button>
<div id="msg"></div><p style="margin-top:22px"><a href="/">Naar de volledige interface</a></p></main>
<script>
const $=i=>document.getElementById(i);
async function scan(){$('net').innerHTML='<option value="">Zoeken…</option>';try{const r=await(await fetch('/api/wifi/scan')).json();
$('net').innerHTML='<option value="">— kies een netwerk —</option>'+r.networks.map(n=>`<option value="${n.ssid.replace(/"/g,'&quot;')}">${n.ssid.replace(/</g,'&lt;')} (${n.rssi} dBm${n.secure?'':', open'})</option>`).join('');
}catch(e){$('net').innerHTML='<option value="">Zoeken mislukt</option>'}}
$('net').onchange=()=>{$('ssid').value=$('net').value};$('scan').onclick=scan;
$('go').onclick=async()=>{const ssid=$('ssid').value.trim();if(!ssid){$('msg').textContent='Kies of typ eerst een netwerk.';return}
$('msg').textContent='Bewaren…';try{const r=await fetch('/api/wifi',{method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify({ssid,password:$('pw').value})});
$('msg').textContent=r.ok?'Bewaard. De sturing herstart en verbindt met "'+ssid+'". Lukt dat, dan verdwijnt dit netwerk en vind je de sturing op http://mazoutketel.local. Lukt het niet, dan komt dit netwerk terug en kun je het opnieuw proberen.':'Bewaren mislukt.'}catch(e){$('msg').textContent='Bewaren mislukt.'}};
scan();
</script></body></html>)HTML";

static void handleSetupPage() {
  if (!authorized()) return;
  server.sendHeader("Cache-Control", "no-store");
  server.send_P(200, "text/html", kSetupPage);
}

static void handleWifiScan() {
  if (!authorized()) return;
  esp_task_wdt_reset();
  int n = WiFi.scanNetworks();  // duurt enkele seconden
  esp_task_wdt_reset();
  JsonDocument doc;
  JsonArray list = doc["networks"].to<JsonArray>();
  for (int i = 0; i < n && list.size() < 20; i++) {
    String ssid = WiFi.SSID(i);
    if (ssid.length() == 0) continue;
    bool seen = false;
    for (JsonObject o : list) {
      if (ssid == (const char*)o["ssid"]) seen = true;
    }
    if (seen) continue;  // hetzelfde netwerk via meerdere toegangspunten
    JsonObject o = list.add<JsonObject>();
    o["ssid"] = ssid;
    o["rssi"] = WiFi.RSSI(i);
    o["secure"] = WiFi.encryptionType(i) != WIFI_AUTH_OPEN;
  }
  WiFi.scanDelete();
  sendJson(doc);
}

// Captive portal: tijdens de eerste setup leidt elke onbekende pagina naar de instelpagina.
static void handleNotFound() {
  if (net.setupMode() && net.apActive()) {
    server.sendHeader("Location", String("http://") + WiFi.softAPIP().toString() + "/setup");
    server.sendHeader("Cache-Control", "no-store");
    server.send(302, "text/plain", "");
    return;
  }
  server.send(404, "text/plain", "Niet gevonden");
}

// Bediening van de nagebootste ketel.
static void handleSim() {
  if (!authorized()) return;
  JsonDocument body;
  if (!readBody(body)) return;
  if (!sim.active) {
    sendError(409, "De simulatie staat niet aan");
    return;
  }
  if (body["reset"] | false) simReset();
  sim.plant.outdoor = constrain((float)(body["outdoor"] | sim.plant.outdoor), -25.0f, 35.0f);
  sim.roomSetpoint = constrain((float)(body["roomSetpoint"] | sim.roomSetpoint), 10.0f, 26.0f);
  int speed = body["speed"] | (int)sim.speed;
  sim.speed = (uint8_t)constrain(speed, 1, 120);
  if (body["tap"] | false) sim.tapUntil = sim.now + 300;  // vijf minuten warm water tappen
  sendOk();
}

static void handleRestart() {
  if (!authorized()) return;
  sendOk();
  scheduleRestart();
}

// Een vergrendelde storing wissen, nadat de oorzaak is nagekeken.
static void handleFaultReset() {
  if (!authorized()) return;
  resetFaults();
  sendOk();
}

// Fabrieksinstellingen: alleen de regeling terugzetten, of alles wissen en herstarten.
static void handleReset() {
  if (!authorized()) return;
  JsonDocument body;
  if (!readBody(body)) return;
  const char* scope = body["scope"] | "";
  if (!strcmp(scope, "settings")) {
    resetRegulation(cfg);
    applyConfigChange();
    handleGetConfig();
  } else if (!strcmp(scope, "all")) {
    sendOk();
    wipePending = true;
    scheduleRestart();
  } else {
    sendError(400, "Kies settings of all");
  }
}

static void handleUpdateDone() {
  if (uploadDenied) {
    server.requestAuthentication(BASIC_AUTH, "Mazoutketel");
    return;
  }
  if (Update.hasError()) {
    sendError(500, "Update mislukt");
  } else {
    sendOk();
    scheduleRestart();
  }
}

static void handleUpdateUpload() {
  HTTPUpload& up = server.upload();
  if (up.status == UPLOAD_FILE_START) {
    uploadDenied = cfg.password.length() > 0 && !server.authenticate("admin", cfg.password.c_str());
    if (uploadDenied) return;
    relays.allOff();  // tijdens het bijwerken draait de regeling niet
    Update.begin(UPDATE_SIZE_UNKNOWN);
  } else if (uploadDenied) {
    return;
  } else if (up.status == UPLOAD_FILE_WRITE) {
    Update.write(up.buf, up.currentSize);
    esp_task_wdt_reset();
  } else if (up.status == UPLOAD_FILE_END) {
    Update.end(true);
  } else if (up.status == UPLOAD_FILE_ABORTED) {
    Update.abort();
  }
}

static void handleIndex() {
  if (!authorized()) return;
  server.sendHeader("Content-Encoding", "gzip");
  server.sendHeader("Cache-Control", "no-cache");
  server.send_P(200, "text/html", (const char*)WEB_INDEX_GZ, WEB_INDEX_GZ_LEN);
}

void webBegin() {
  server.on("/", HTTP_GET, handleIndex);
  server.on("/api/status", HTTP_GET, handleStatus);
  server.on("/api/config", HTTP_GET, handleGetConfig);
  server.on("/api/config", HTTP_POST, handlePostConfig);
  server.on("/api/history", HTTP_GET, handleHistory);
  server.on("/api/sensors", HTTP_GET, handleSensors);
  server.on("/api/sensors/assign", HTTP_POST, handleAssign);
  server.on("/api/relay-test", HTTP_POST, handleRelayTest);
  server.on("/api/wifi", HTTP_POST, handleWifi);
  server.on("/api/sim", HTTP_POST, handleSim);
  server.on("/api/restart", HTTP_POST, handleRestart);
  server.on("/api/reset", HTTP_POST, handleReset);
  server.on("/api/fault-reset", HTTP_POST, handleFaultReset);
  server.on("/api/update", HTTP_POST, handleUpdateDone, handleUpdateUpload);
  server.on("/setup", HTTP_GET, handleSetupPage);
  server.on("/api/wifi/scan", HTTP_GET, handleWifiScan);
  server.onNotFound(handleNotFound);
  server.begin();
}

void webLoop() {
  server.handleClient();
  if (restartPending && (int32_t)(millis() - restartAt) >= 0) {
    relays.allOff();
    if (wipePending) factoryReset();  // wist alles en herstart zelf
    ESP.restart();
  }
}
#endif
