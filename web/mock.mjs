// Nagebootste ketel om de webinterface op de pc te bekijken, zonder ESP32.
//   node web/mock.mjs      -> http://localhost:8099
// Dit bootst alleen de API na met een eenvoudig model; de echte regellogica
// staat in firmware/lib/control en wordt daar getest.
import { createServer } from 'node:http';
import { readFileSync } from 'node:fs';
import { fileURLToPath } from 'node:url';

const PORT = Number(process.env.PORT || 8099);
const indexPath = fileURLToPath(new URL('./index.html', import.meta.url));

const cfg = {
  mode: 'auto',
  curve: { type: 'manual', slope: 1.6, level: 30, heatLimit: 18, designOutdoor: -10, exponent: 1.3, outdoorCold: -10, targetCold: 75, outdoorWarm: 18, targetWarm: 40, shift: 0, minTarget: 55, maxTarget: 80 },
  burner: { hysteresis: 6, maxTemp: 85, minOn: 120, minOff: 180, nozzleLph: 2 },
  dhw: { enabled: true, setpoint: 55, ecoSetpoint: 40, hysteresis: 7, boilerBoost: 15, priority: true, maxChargeMin: 45,
         legionellaEnabled: true, legionellaTemp: 62, legionellaDay: 6, legionellaStart: 180,
         schedule: [{ days: 31, start: 330, end: 1320 }, { days: 96, start: 420, end: 1380 }] },
  heating: { source: 'thermostat', fallback: 'thermostat', haTimeout: 600, comfortTemp: 20.5, ecoTemp: 17, roomHysteresis: 0.3,
             summerTemp: 18, pumpReleaseTemp: 45, postRun: 300, schedule: [] },
  tank: { price: 0.95, table: [{ cm: 45, l: 620 }, { cm: 90, l: 1000 }, { cm: 135, l: 1380 }, { cm: 180, l: 2000 }], sensor: 'ultrasonic', shape: 'table', capacity: 2000, height: 180, sensorOffset: 0, lowWarningPct: 15,
          probeRange: 200, probeOffset: 0, density: 0.84 },
  hw: { simulation: false, shadow: true, thermostatInput: true, autoSwitchInput: false, faultInput: false, burnerRelay: 1, chPumpRelay: 2, dhwPumpRelay: 3 },
  system: { name: 'Mazoutketel', hasPassword: false, hasApPassword: false },
  mqtt: { enabled: true, host: '192.168.1.10', port: 1883, user: 'mqtt', hasPassword: true },
};

const sim = { boiler: 58, dhw: 51, room: 19.6, outdoor: 4.2, burner: false, chPump: false, dhwPump: false, charging: false,
              starts: 412, run: 96 * 3600, t0: Date.now() };
const simCtl = { speed: 1 };
let demoFaults = [];  // storingen om de meldingen te bekijken, zie /mock/faults
const sensors = [
  { index: 0, address: '28FF641E8B160331', role: 'boiler' },
  { index: 1, address: '28FF2A7C8B1603C4', role: 'dhw' },
  { index: 2, address: '28AA5D0F4B140188', role: 'flow' },
  { index: 3, address: '28AA91C24B1401E7', role: null },
];

function curve(out) {
  const c = cfg.curve;
  let v;
  if (c.type === 'linear') v = c.level + c.slope * (c.heatLimit - out);
  else if (c.type === 'nonlinear') {
    const span = c.heatLimit - c.designOutdoor, x = (c.heatLimit - out) / span;
    v = c.level + c.slope * span * (x > 0 ? Math.pow(x, 1 / c.exponent) : x);
  } else {
    const t = Math.min(1, Math.max(0, (out - c.outdoorCold) / (c.outdoorWarm - c.outdoorCold)));
    v = c.targetCold + t * (c.targetWarm - c.targetCold);
  }
  return Math.min(c.maxTarget, Math.max(c.minTarget, v + c.shift));
}

function step(dt) {
  const s = sim;
  const heatDemand = cfg.mode === 'auto' && s.outdoor < cfg.heating.summerTemp && s.room < cfg.heating.comfortTemp;
  if (cfg.mode !== 'off' && cfg.dhw.enabled && s.dhw <= cfg.dhw.setpoint - cfg.dhw.hysteresis) s.charging = true;
  if (s.dhw >= cfg.dhw.setpoint || cfg.mode === 'off' || !cfg.dhw.enabled) s.charging = false;
  const chActive = heatDemand && !(s.charging && cfg.dhw.priority);
  const hadTarget = s.target != null;
  s.target = s.charging ? cfg.dhw.setpoint + cfg.dhw.boilerBoost : chActive ? curve(s.outdoor) : null;
  s.now = (s.now || 0) + dt;
  if (hadTarget && s.target == null) s.postRunUntil = s.now + cfg.heating.postRun;   // nadraai na elke warmtevraag
  s.heatDemand = heatDemand; s.chActive = chActive;
  if (s.target != null && s.boiler <= s.target - cfg.burner.hysteresis && !s.burner) { s.burner = true; s.starts++; }
  if (s.target == null || s.boiler >= s.target) s.burner = false;
  s.dhwPump = s.charging && s.boiler > s.dhw + 3;
  s.chPump = chActive && s.boiler >= cfg.heating.pumpReleaseTemp;
  s.postRunLeft = s.target == null && s.postRunUntil > s.now ? Math.round(s.postRunUntil - s.now) : 0;
  s.state = s.charging ? 'dhw' : chActive ? 'heating' : s.postRunLeft ? 'postrun' : cfg.mode === 'off' ? 'off' : 'standby';
  const qCh = s.chPump ? 0.3 * (s.boiler - s.room) : 0, qDhw = s.dhwPump ? 1.0 * (s.boiler - s.dhw) : 0;
  s.boiler += ((s.burner ? 25 : 0) - qCh - qDhw - 0.01 * (s.boiler - 15)) * dt / 300;
  s.dhw += (qDhw - 0.03 * (s.dhw - 15)) * dt / 627;
  s.room += (qCh - 0.25 * (s.room - s.outdoor)) * dt / 20000;
  if (s.burner) s.run += dt;
}

// Vul de grafiek met een gesimuleerde dag.
const history = { interval: 60, boiler: [], dhw: [], outdoor: [], flags: [] };
const record = () => {
  const r = v => Math.round(v * 10) / 10;
  history.boiler.push(r(sim.boiler)); history.dhw.push(r(sim.dhw)); history.outdoor.push(r(sim.outdoor));
  history.flags.push((sim.burner ? 1 : 0) | (sim.chPump ? 2 : 0) | (sim.dhwPump ? 4 : 0));
  for (const k of ['boiler', 'dhw', 'outdoor', 'flags']) if (history[k].length > 1440) history[k].shift();
};
for (let m = 0; m < 1440; m++) {
  sim.outdoor = 4 + 4 * Math.sin((m - 600) / 1440 * 2 * Math.PI);
  for (let i = 0; i < 60; i++) step(1);
  record();
}
sim.run = 96 * 3600; sim.starts = 412;
setInterval(() => step(1), 1000);
setInterval(record, 60000);

function merge(target, patch) {
  for (const k in patch) {
    if (k === 'password') { target.hasPassword = patch[k].length > 0; continue; }
    if (k === 'apPassword') { target.hasApPassword = patch[k].length > 0; continue; }
    if (patch[k] && typeof patch[k] === 'object' && !Array.isArray(patch[k])) merge(target[k] ??= {}, patch[k]);
    else target[k] = patch[k];
  }
}

// Fabriekswaarden van de regeling, zoals firmware/lib/control/src/Presets.h. De tank, de sproeier,
// de bron van de CV-vraag en al de rest blijven staan.
function resetRegulation() {
  cfg.mode = 'auto';
  Object.assign(cfg.curve, { type: 'nonlinear', slope: 1.6, level: 30, heatLimit: 18, designOutdoor: -10, exponent: 1.3, outdoorCold: -10, targetCold: 75, outdoorWarm: 18, targetWarm: 40, shift: 0, minTarget: 60, maxTarget: 80 });
  Object.assign(cfg.burner, { hysteresis: 8, maxTemp: 85, minOn: 240, minOff: 360 });
  Object.assign(cfg.dhw, { enabled: true, setpoint: 55, ecoSetpoint: 40, hysteresis: 7, boilerBoost: 15, priority: false, maxChargeMin: 45, legionellaEnabled: true, legionellaTemp: 62, legionellaDay: 6, legionellaStart: 180, schedule: [] });
  Object.assign(cfg.heating, { haTimeout: 600, comfortTemp: 20.5, ecoTemp: 17, roomHysteresis: 0.3, summerTemp: 18, pumpReleaseTemp: 50, postRun: 300, schedule: [] });
}

// De gekozen bron van de CV-vraag werkt: de thermostaat altijd, Home Assistant als MQTT aan staat.
const primaryOk = () => cfg.heating.source === 'thermostat' || (cfg.heating.source === 'ha' && cfg.mqtt.enabled);

function status() {
  const s = sim, dist = 62.4, level = cfg.tank.height - dist, now = new Date();
  let liters = level / cfg.tank.height * cfg.tank.capacity;
  if (cfg.tank.shape === 'table' && cfg.tank.table.length) { let pc = 0, pl = 0; liters = cfg.tank.table.at(-1).l; for (const p of cfg.tank.table) { if (level <= p.cm) { liters = pl + (level - pc) / (p.cm - pc) * (p.l - pl); break; } pc = p.cm; pl = p.l; } }
  const pct = liters / cfg.tank.capacity * 100, lph = cfg.burner.nozzleLph;
  const p = n => String(n).padStart(2, '0');
  return {
    name: cfg.system.name, uptime: Math.round((Date.now() - s.t0) / 1000), state: s.state, shadow: cfg.hw.shadow,
    summer: s.outdoor >= cfg.heating.summerTemp, source: primaryOk() ? cfg.heating.source : cfg.heating.fallback === 'off' ? 'none' : cfg.heating.fallback,
    target: s.target,
    why: { postRunLeft: s.postRunLeft || 0, burnerMinOnLeft: 0, burnerRestLeft: 0, chRequest: s.room < cfg.heating.comfortTemp,
           chBlock: cfg.mode === 'off' ? 'modeOff' : cfg.mode === 'dhw' ? 'dhwOnly' : s.outdoor >= cfg.heating.summerTemp ? 'summer' : s.charging && cfg.dhw.priority ? 'dhwPriority' : null,
           chPumpWaiting: !!s.chActive && !s.chPump, dhwCharging: s.charging,
           dhwReason: cfg.mode !== 'off' && cfg.dhw.enabled ? 'comfort' : null, dhwSetpoint: cfg.mode !== 'off' && cfg.dhw.enabled ? cfg.dhw.setpoint : null },
    time: `${now.getFullYear()}-${p(now.getMonth() + 1)}-${p(now.getDate())} ${p(now.getHours())}:${p(now.getMinutes())}`,
    temps: { boiler: s.boiler, dhw: s.dhw, flow: s.chPump ? s.boiler - 4 : 31, return: s.chPump ? s.boiler - 16 : 28,
             outdoor: s.outdoor, room: 16, humidity: 54 },
    out: { burner: s.burner, chPump: s.chPump, dhwPump: s.dhwPump },
    relays: [false, false, false, false],
    faults: [...demoFaults, ...(primaryOk() ? [] : ['demandFallback'])],
    tank: { distance: dist, level, liters, pct, low: pct < cfg.tank.lowWarningPct },
    burner: { starts: s.starts, runSeconds: Math.round(s.run), liters: s.run / 3600 * cfg.burner.nozzleLph },
    usage: { today: 6.4, yesterday: 11.8, month: 142.5, lastMonth: 96.1, year: 1264, lastYear: 1810, total: s.run / 3600 * lph, price: cfg.tank.price, clock: true },
    inputs: { thermostat: s.room < cfg.heating.comfortTemp, autoSwitch: true, fault: false },
    sim: { active: cfg.hw.simulation, speed: simCtl.speed, outdoor: s.outdoor, room: s.room, roomSetpoint: cfg.heating.comfortTemp, tapping: false },
    wifi: { connected: true, ssid: 'Thuisnetwerk', ip: '192.168.1.50', rssi: -58, ap: false },
    mqtt: { enabled: cfg.mqtt.enabled, connected: cfg.mqtt.enabled, haOnline: cfg.mqtt.enabled, demandKnown: true, demand: sim.room < cfg.heating.comfortTemp },
  };
}

const json = (res, obj, code = 200) => { res.writeHead(code, { 'Content-Type': 'application/json' }); res.end(JSON.stringify(obj)); };

createServer((req, res) => {
  let body = '';
  req.on('data', c => { body += c; });
  req.on('end', () => {
    const url = req.url.split('?')[0];
    let data = {};
    try { if (body && req.headers['content-type']?.includes('json')) data = JSON.parse(body); } catch { return json(res, { ok: false, error: 'Ongeldige gegevens' }, 400); }
    if (url === '/' || url === '/index.html') {
      res.writeHead(200, { 'Content-Type': 'text/html; charset=utf-8', 'Cache-Control': 'no-cache' });
      return res.end(readFileSync(indexPath));
    }
    if (url === '/api/status') return json(res, status());
    if (url === '/api/config') { if (req.method === 'POST') merge(cfg, data); return json(res, cfg); }
    if (url === '/api/history') return json(res, history);
    if (url === '/api/sensors') return json(res, { sensors: sensors.map((s, i) => ({ ...s, temp: [sim.boiler, sim.dhw, 31, 21.4][i] })) });
    if (url === '/api/sensors/assign') {
      sensors.forEach(s => { if (s.role === data.role) s.role = null; });
      if (sensors[data.index]) sensors[data.index].role = data.role;
      return json(res, { ok: true });
    }
    if (url === '/api/relay-test') return cfg.hw.shadow ? json(res, { ok: true }) : json(res, { ok: false, error: 'Testen kan alleen in schaduwmodus' }, 409);
    if (url === '/api/wifi/scan') return json(res, { networks: [{ ssid: 'Thuisnetwerk', rssi: -58, secure: true }, { ssid: 'Buren', rssi: -81, secure: true }, { ssid: 'Gastennet', rssi: -72, secure: false }] });
    // Alleen in deze nabootsing: storingen tonen om de meldingen te bekijken,
    // bv. POST /mock/faults {"faults":["noHeatRise","boilerUnstable"]}.
    if (url === '/mock/faults') { demoFaults = Array.isArray(data.faults) ? data.faults : []; return json(res, { ok: true }); }
    if (url === '/api/fault-reset') { demoFaults = demoFaults.filter(f => f !== 'noHeatRise' && f !== 'boilerMismatch'); return json(res, { ok: true }); }
    if (url === '/api/reset') {
      if (data.scope === 'settings') { resetRegulation(); return json(res, cfg); }
      if (data.scope === 'all') return json(res, { ok: true });
      return json(res, { ok: false, error: 'Kies settings of all' }, 400);
    }
    if (url === '/api/sim') { if (data.outdoor != null) sim.outdoor = data.outdoor; if (data.roomSetpoint != null) cfg.heating.comfortTemp = data.roomSetpoint; if (data.speed) simCtl.speed = data.speed; return json(res, { ok: true }); }
    if (['/api/wifi', '/api/restart', '/api/update'].includes(url)) return json(res, { ok: true });
    res.writeHead(404); res.end('Niet gevonden');
  });
}).listen(PORT, () => console.log(`Nagebootste ketel op http://localhost:${PORT}`));
