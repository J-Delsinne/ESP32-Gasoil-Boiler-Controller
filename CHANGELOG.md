# Changelog

All notable changes to this project are listed here. The format follows [Keep a Changelog](https://keepachangelog.com/en/1.1.0/) and the versions follow [Semantic Versioning](https://semver.org/).

## [Unreleased]

### Added

- The interface explains what the controller is doing and why. A small countdown next to the state shows the remaining pump overrun, the burner's minimum run time or its rest time. A new "Verwarming" line shows where the heating demand comes from (Home Assistant, the room thermostat, or the reserve source when the chosen one is silent) and what blocks it (mode, summer mode, hot-water priority, pump waiting for the boiler). The hot-water line shows which setpoint applies and why.
- The same explanation in Home Assistant as three text sensors (Uitleg, Verwarming, Warm water status), in `/api/status` under `why`, and in the `status` output of the serial console.
- The password of the emergency hotspot can be set on the System page, through the API (`system.apPassword`) and on the serial console (`set hotspot`). Until one is set, the default still applies. The System page shows whether a custom password is in use.
- Factory settings. "Regeling terugzetten" on the System page puts the heating curve, the burner, hot water and the schedules back to a preset and keeps the installation settings (tank, demand source, relays, inputs, passwords, network). "Alles wissen" erases the whole controller, Wi-Fi included, and restarts it as a new device. Also available as `POST /api/reset` and as `fabrieksreset regeling` / `fabrieksreset alles` on the serial console.

- Sensor monitoring. A reading only reaches the control if it fits the previous one; a sensor that keeps jumping is declared unreliable until it has been calm for five minutes. For the boiler sensor that blocks the burner. New faults: `boilerUnstable`, `dhwUnstable`, `outdoorUnstable`, `flowUnstable`.
- Heat-rise check. If the burner runs four minutes without a pump and the boiler reading does not rise 2 K, the burner is locked (fault `noHeatRise`) until the fault is cleared: button "Storing wissen", `POST /api/fault-reset` or `storing wissen` on the console.
- Comparison with the flow sensor. If the boiler sensor reads 25 K or more below the flow, the burner is blocked at once (fault `boilerMismatch`) and locked after a minute. This catches a sensor that is calm but wrong.
- The flow sensor is a second limit on the boiler temperature: at the maximum boiler temperature the burner stops, at the overheat temperature the overheat handling starts, also without a usable boiler sensor.

### Fixed

- A failing boiler sensor could fire the burner. On the first installation the sensor started returning valid messages with random temperatures between -53 and +111 °C. The controller followed them: frost protection started in mode Off and the burner ran without a pump. The sensor monitoring above rejects such readings; the recorded values are now a test case.

### Changed

- A new controller now starts from the factory preset, meant for a classic oil boiler with radiators in a moderately insulated house: non-linear curve (about 75 °C at -10 °C outside), boiler never asked below 60 °C, hysteresis 8 K, at least 4 minutes on and 6 minutes off, heating pump released from 50 °C, hot water without priority. Settings that are already stored do not change.

## [0.9.0] - 2026-11-27

First public version. A pre-release: the firmware runs on the bench and the cabinet is built, but the controller has not yet run a real boiler.

### Firmware

- Control core in plain C++ with 45 unit tests: heating curve (manual, linear, non-linear), burner control with hysteresis and minimum on and off times, hot water with priority, schedule, legionella cycle and charge time-out, demand sources with fallback, summer mode, frost protection, overheat handling, pump overrun and anti-seize.
- Hardware layer for the ESP32-WROOM-32: active-low relay board, DS18B20 sensors on two buses, A02YYUW tank sensor, DHT11, three optocoupler inputs.
- Oil tank: rectangular, horizontal cylinder or a strapping table; consumption and cost per day, month and year.
- Web interface in a single file, with first-time setup through an open hotspot and captive portal.
- Home Assistant through MQTT discovery, with a heat-demand switch for room-by-room heating.
- Shadow mode, simulation mode with a thermal model, over-the-air updates, watchdog.
- Serial console for commissioning, including a `dht` diagnostic command.
- Test build for the ESP32-C6.

### Hardware

- Installation dossier with wiring diagrams, bill of materials, terminal list, order of work and checklists.
- Printable label for the cabinet lid with the connection diagram and the terminal list.
- 3D-printable cabinet with DIN rail and perforated mounting plate, adjustable board spacers, a screw cap with a 100 × 8 mm internal thread that carries the tank sensor, an outdoor sensor holder, pipe clamps and a DHT11 case.

### Known limitations

- The controller has not yet operated the boiler it was built for.
- MQTT has not been verified against a live broker.
- A room sensor on the controller itself is not supported as a demand source yet; choosing it falls back to the reserve source.
- The hydrostatic tank probe is prepared in the control core, but there is no read-out for it in the firmware.
- The interface, the console and the dossier are in Dutch only.

[0.9.0]: https://github.com/J-Delsinne/ESP32-Gasoil-Boiler-Controller/releases/tag/v0.9.0
