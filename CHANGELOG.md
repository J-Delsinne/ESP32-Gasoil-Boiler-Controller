# Changelog

All notable changes to this project are listed here. The format follows [Keep a Changelog](https://keepachangelog.com/en/1.1.0/) and the versions follow [Semantic Versioning](https://semver.org/).

## [Unreleased]

### Added

- The password of the emergency hotspot can be set on the System page, through the API (`system.apPassword`) and on the serial console (`set hotspot`). Until one is set, the default still applies. The System page shows whether a custom password is in use.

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
