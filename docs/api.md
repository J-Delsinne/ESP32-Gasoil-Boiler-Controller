# API reference

The controller serves its web interface and a small JSON API on port 80. The interface in [`web/index.html`](../web/index.html) uses nothing else, so everything it can do is available here. For Home Assistant, use MQTT instead: see [home-assistant.md](home-assistant.md).

Base address: `http://mazoutketel.local` or the IP address shown on the serial console.

## Authentication

Without an interface password, the API is open to everyone on your network. Once a password is set on the System page, every request needs HTTP Basic authentication with user name `admin` and that password.

```sh
curl -u admin:yourpassword http://mazoutketel.local/api/status
```

Error responses are JSON: `{"ok": false, "error": "…"}`. The message text is Dutch.

## Endpoints

| Method | Path | Purpose |
|---|---|---|
| GET | `/` | The web interface (gzip-compressed HTML) |
| GET | `/setup` | The Wi-Fi setup page used by the captive portal |
| GET | `/api/status` | Live measurements, outputs and state |
| GET | `/api/config` | All settings |
| POST | `/api/config` | Change settings; returns the resulting settings |
| GET | `/api/history` | The last 24 hours, one sample per minute |
| GET | `/api/sensors` | Temperature sensors found on bus A |
| POST | `/api/sensors/assign` | Give a sensor its role |
| POST | `/api/relay-test` | Switch one relay on for two seconds |
| GET | `/api/wifi/scan` | Networks in range |
| POST | `/api/wifi` | Store Wi-Fi credentials and restart |
| POST | `/api/sim` | Drive the simulated installation |
| POST | `/api/restart` | Restart the controller |
| POST | `/api/reset` | Restore the factory settings, or wipe everything |
| POST | `/api/fault-reset` | Clear a locked fault (`noHeatRise`, `boilerMismatch`) after the cause has been checked |
| POST | `/api/update` | Upload new firmware |

### GET /api/status

```json
{
  "name": "Mazoutketel",
  "uptime": 46,
  "state": "standby",
  "shadow": true,
  "sim": { "active": false, "speed": 1, "outdoor": 5, "room": 19, "roomSetpoint": 20.5, "tapping": false },
  "summer": false,
  "source": "thermostat",
  "target": null,
  "why": { "postRunLeft": 0, "burnerMinOnLeft": 0, "burnerRestLeft": 0, "chRequest": false, "chBlock": null, "chPumpWaiting": false, "dhwCharging": false, "dhwReason": "comfort", "dhwSetpoint": 55 },
  "time": "2026-11-18 21:45",
  "temps": { "boiler": 58.3, "dhw": 48.8, "flow": 31.0, "return": 28.0, "outdoor": 2.0, "room": 19.5, "humidity": 57 },
  "out": { "burner": false, "chPump": false, "dhwPump": false },
  "relays": [false, false, false, false],
  "inputs": { "thermostat": false, "autoSwitch": true, "fault": false },
  "faults": [],
  "tank": { "distance": 68.4, "level": 111.6, "liters": 1233, "pct": 61.7, "low": false },
  "burner": { "starts": 412, "runSeconds": 345600, "liters": 240.0 },
  "usage": { "today": 3.1, "yesterday": 4.4, "month": 61.0, "lastMonth": 118.2, "year": 240.0, "lastYear": 0, "total": 240.0, "price": 1.0, "clock": true },
  "wifi": { "connected": true, "ssid": "Home", "ip": "192.168.1.50", "rssi": -58, "ap": false, "setup": false },
  "mqtt": { "enabled": true, "connected": true, "haOnline": true, "demandKnown": true, "demand": false }
}
```

| Field | Meaning |
|---|---|
| `state` | `off`, `manual`, `standby`, `dhw`, `heating`, `postrun`, `frost` or `fault` |
| `shadow` | `true` while shadow mode keeps the relays off |
| `source` | Where the heating demand comes from right now: `ha`, `room`, `thermostat`, `on` or `none` |
| `target` | Boiler target in °C, or `null` when nothing asks for heat |
| `why` | Why the controller does what it does; see below |
| `temps` | °C; `null` for a sensor that is missing or faulty. `room` and `humidity` come from the DHT11 |
| `out` | What the control logic wants |
| `relays` | What the relay outputs actually do. In shadow mode these stay `false` |
| `inputs` | Raw state of the three optocoupler inputs, whether or not they are enabled |
| `faults` | Any of `boilerSensor`, `dhwSensor`, `outdoorSensor`, `burnerLockout`, `overheat`, `demandFallback`, `dhwTimeout`, and from the sensor monitoring: `boilerUnstable`, `dhwUnstable`, `outdoorUnstable`, `flowUnstable` (the reading jumps and is not trusted), `boilerMismatch` (the boiler reads far below the flow; locked after a minute) and `noHeatRise` (the burner ran without the boiler getting warmer; locked). A locked fault stays until `POST /api/fault-reset` |
| `temps` | The raw readings, also for a sensor that is not trusted, so the interface shows what the sensor says |
| `tank` | `distance` and `level` in cm, `liters`, `pct`, and `low` when below the warning level |
| `burner` | Totals since installation; `liters` is estimated from run time and nozzle flow |
| `usage` | Estimated litres per period; `price` is the price per litre; `clock` tells whether the time is synchronised |

The `why` object explains the current behaviour. It never influences the control logic. Times are in seconds; `0` means "not applicable".

| Field | Meaning |
|---|---|
| `postRunLeft` | Remaining pump overrun after the demand ended |
| `burnerMinOnLeft` | The burner stays on at least this long (minimum run time), even when the demand is gone |
| `burnerRestLeft` | There is demand and the boiler is cold enough, but the burner may only start after this rest time |
| `chRequest` | The active demand source asks for heating |
| `chBlock` | Why heating is not allowed: `modeOff`, `dhwOnly`, `summer`, `dhwPriority`, or `null` |
| `chPumpWaiting` | Heating is active, but the pump waits until the boiler reaches its release temperature |
| `dhwCharging` | The hot-water tank is being charged |
| `dhwReason` | Which setpoint applies: `comfort` (inside the schedule), `eco` (outside it), `legionella`, or `null` when hot water is off |
| `dhwSetpoint` | The temperature the tank has to reach right now |

Whether the demand comes from the reserve source is in `faults` (`demandFallback`), and the source itself is in `source`.

### GET and POST /api/config

`GET` returns one JSON object with these groups:

| Group | Contents |
|---|---|
| `mode` | `off`, `dhw` or `auto` |
| `curve` | Heating curve: `type`, the formula parameters, the two manual points, `shift`, `minTarget`, `maxTarget` |
| `burner` | `hysteresis`, `maxTemp`, `minOn`, `minOff`, `nozzleLph` |
| `dhw` | Hot water: setpoints, hysteresis, priority, maximum charge time, legionella cycle, `schedule` |
| `heating` | Demand `source` and `fallback`, `haTimeout`, room temperatures, `summerTemp`, `pumpReleaseTemp`, `postRun`, `schedule` |
| `tank` | `sensor`, `shape`, `capacity`, `height`, `sensorOffset`, `lowWarningPct`, `density`, `price`, and `table` with `{cm, l}` points |
| `hw` | `shadow`, `simulation`, which inputs are wired, `inputsActiveHigh`, and the relay channel per function |
| `system` | `name`, `hasPassword`, `hasApPassword` |
| `mqtt` | `enabled`, `host`, `port`, `user`, `hasPassword` |

Passwords are never returned; `hasPassword` and `hasApPassword` only say whether one is set. To change them, post `system.password` (interface, up to 32 characters) or `system.apPassword` (emergency hotspot, 8 to 63 characters; an empty string restores the default).

`POST` accepts the same structure. Send only what you want to change; everything else keeps its value. Every value is clamped to a safe range before it is stored, and the response is the configuration as it now stands.

```sh
curl -X POST http://mazoutketel.local/api/config \
  -H "Content-Type: application/json" \
  -d '{"curve": {"shift": 2}, "dhw": {"enabled": true}}'
```

### GET /api/history

```json
{ "interval": 60, "boiler": [58.3, 58.1], "dhw": [48.8, 48.7], "outdoor": [2.0, 2.0], "flags": [1, 1] }
```

Four arrays of equal length, oldest first, one entry per `interval` seconds. Temperatures are in °C with one decimal, or `null`. `flags` is a bit field per sample with the state of the burner and the pumps.

### GET /api/sensors and POST /api/sensors/assign

```json
{ "sensors": [ { "index": 0, "address": "28FF641E0F1A2B3C", "temp": 58.3, "role": "boiler" } ] }
```

`role` is `boiler`, `dhw`, `flow`, `return` or `null`. To assign one:

```json
{ "role": "boiler", "index": 0 }
```

The assignment is stored by sensor address, so it survives a restart and a different order on the bus. The outdoor sensor has its own bus and needs no assignment.

### POST /api/relay-test

```json
{ "channel": 1 }
```

Switches relay 1 to 4 on for two seconds. Only allowed in shadow mode; otherwise the answer is `409`.

### GET /api/wifi/scan and POST /api/wifi

The scan takes a few seconds and returns up to 20 networks:

```json
{ "networks": [ { "ssid": "Home", "rssi": -58, "secure": true } ] }
```

```json
{ "ssid": "Home", "password": "…" }
```

Storing credentials restarts the controller. If it cannot connect, the setup hotspot returns.

### POST /api/sim

Only while simulation mode is on (`hw.simulation` in the settings); otherwise `409`. All fields are optional.

```json
{ "outdoor": -5, "roomSetpoint": 21, "speed": 60, "tap": true, "reset": false }
```

| Field | Effect |
|---|---|
| `outdoor` | Simulated outdoor temperature, -25 to 35 °C |
| `roomSetpoint` | Setpoint of the simulated room thermostat, 10 to 26 °C |
| `speed` | Time acceleration, 1 to 120 |
| `tap` | Draw hot water for five simulated minutes |
| `reset` | Start the simulated installation again from cold |

### POST /api/reset

```json
{ "scope": "settings" }
```

| `scope` | Effect |
|---|---|
| `settings` | Puts the control settings back to the factory preset: heating curve, burner, hot water, summer limit, pump release temperature, pump overrun and both schedules. Everything that belongs to the installation stays: tank, nozzle flow and oil price, demand source and its reserve, relays and inputs, name, passwords, Wi-Fi and MQTT. Returns the resulting settings, like `POST /api/config` |
| `all` | Erases the whole non-volatile storage (settings, Wi-Fi, passwords, sensor roles, burner hours) and restarts. The controller comes back as a new device: shadow mode on and the open setup hotspot |

Any other value gives `400`. The factory preset itself is `factorySettings()` in [`Presets.h`](../firmware/lib/control/src/Presets.h); see [architecture.md](architecture.md#factory-preset).

### POST /api/update

Multipart upload of a firmware file, as built by `pio run -e board` (`firmware/.pio/build/board/firmware.bin`). All relays are switched off when the upload starts. After a successful upload the controller restarts into the new firmware.

```sh
curl -F "firmware=@firmware.bin" http://mazoutketel.local/api/update
```

## Serial console

115200 baud over USB. Type a command and press Enter; `help` lists them. The console prints a status block every minute.

| Command | Effect |
|---|---|
| `status` | All measurements, outputs, network state and faults |
| `scan` | List the temperature sensors on bus A |
| `assign <ketel\|vat\|aanvoer\|retour> <nr>` | Give sensor `nr` from `scan` its role |
| `dht` | Check the DHT11: line level and one reading |
| `wifi <name> <password>` | Store Wi-Fi credentials and restart |
| `set schaduw <0\|1>` | Shadow mode off or on |
| `set thermostaat <0\|1>` | Room thermostat input wired |
| `set schakelaar <0\|1>` | Auto/manual input wired |
| `set storing <0\|1>` | Burner fault input wired |
| `set relais <brander\|cv\|boiler> <1..4>` | Move a function to another relay channel |
| `set wachtwoord` | Clear the interface password |
| `set hotspot [password]` | Set the password of the emergency hotspot (8 to 63 characters); without a password, restore the default |
| `test <1..4>` | Switch a relay on for two seconds (shadow mode only) |
| `storing wissen` | Clear a locked fault after the cause has been checked |
| `fabrieksreset regeling` | Put the control settings back to the factory preset; the installation settings stay |
| `fabrieksreset alles` | Erase everything, including Wi-Fi, passwords and counters, and restart |
