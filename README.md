# ESP32 Gasoil Boiler Controller

[![CI](https://github.com/J-Delsinne/ESP32-Gasoil-Boiler-Controller/actions/workflows/ci.yml/badge.svg)](https://github.com/J-Delsinne/ESP32-Gasoil-Boiler-Controller/actions/workflows/ci.yml)
[![License: MIT](https://img.shields.io/badge/license-MIT-blue.svg)](LICENSE)
![Platform: ESP32](https://img.shields.io/badge/platform-ESP32-informational)
![Framework: Arduino / PlatformIO](https://img.shields.io/badge/framework-Arduino%20%2F%20PlatformIO-orange)
![Home Assistant: MQTT discovery](https://img.shields.io/badge/Home%20Assistant-MQTT%20discovery-41BDF5)

An ESP32 controller that replaces the electro-mechanical thermostats of an oil-fired (gasoil, "mazout") central-heating boiler. It runs a weather-compensated heating curve, heats domestic hot water independently of the room thermostat, measures the oil tank, serves its own web interface and reports to Home Assistant over MQTT.

This repository holds everything needed to build one: the firmware, a complete wiring and installation dossier, and a 3D-printable cabinet.

**Nederlands:** zie [README.nl.md](README.nl.md).

![The web interface: overview page](docs/images/ui-overzicht.png)

> [!NOTE]
> The web interface, the serial console and the installation dossier are written in Dutch (Belgium). The code comments are Dutch too. This README, the [architecture notes](docs/architecture.md) and the [API reference](docs/api.md) are in English.

> [!WARNING]
> This project switches 230 V and controls a combustion appliance. Work on it only if you are qualified to do so, always with the circuit switched off, and follow your local electrical code. The design keeps the mechanical safety devices in the burner line and never lets software override them, but you build and use it at your own risk. Nothing here changes the burner itself (nozzle, ignition, flame supervision); that stays with your service technician.

## Contents

- [Why](#why)
- [What it does](#what-it-does)
- [Project status](#project-status)
- [How it fits together](#how-it-fits-together)
- [Hardware](#hardware)
- [Web interface](#web-interface)
- [Getting started](#getting-started)
- [Home Assistant](#home-assistant)
- [Repository layout](#repository-layout)
- [Documentation](#documentation)
- [Safety design](#safety-design)
- [Contributing](#contributing)
- [License](#license)

## Why

The original installation is a classic one: an on/off oil boiler, a heating circuit with its own pump and a manual mixing valve, a 150 L hot-water tank heated through a coil with its own pump, two mechanical water thermostats and one 230 V room thermostat. Its main flaw: the hot-water tank could only heat up while the room thermostat was calling for heat. There was also no weather compensation, no insight into what the boiler was doing and no link to home automation.

## What it does

**Heating**

- Weather-compensated boiler temperature with three curve types: a manual two-point line, a linear formula and a non-linear formula with a radiator exponent. The interface draws the curve live.
- Outdoor cut-off temperature ("summer mode") with hysteresis; hot water keeps working.
- Minimum boiler temperature (60 °C by default) against condensation, and a software maximum.
- Burner hysteresis with minimum on and off times against short cycling.
- Heating pump released only above a minimum boiler temperature, with pump overrun to use residual heat.
- The mixing valve stays manual: the curve controls the boiler temperature, not a valve.

**Domestic hot water**

- Heats the tank whenever it drops below its setpoint, independently of the room thermostat.
- Priority over heating (optional), maximum charge time with lock-out, weekly schedule and a weekly legionella cycle.
- The tank pump only runs while the boiler is warmer than the tank.

**Heat demand** — selectable in the interface

- Home Assistant over MQTT (room-by-room heating), with a time-out that falls back to a reserve source.
- The existing 230 V room thermostat, read through an optocoupler.

**Oil tank**

- Ultrasonic level sensor (A02YYUW) in a spare tank opening.
- Rectangular tank, horizontal cylinder, or a strapping table for tanks whose volume is not proportional to height.
- Consumption estimated from burner run time and nozzle flow, per day, month and year, in litres and in euro.

**Operation**

- Built-in web interface, also usable on a phone. No cloud, no app.
- The interface says what the controller is doing and why: where the heating demand comes from, what blocks it, and a countdown for the pump overrun and the burner timers.
- Home Assistant integration through MQTT discovery: 39 entities.
- Shadow mode: the controller measures and shows what it would do, while the old thermostats still run the boiler.
- Simulation mode: a thermal model of the installation replaces the sensors, so you can try settings at 60 times real speed.
- Firmware updates over Wi-Fi from the browser.
- First-time setup through an open hotspot with a captive portal.
- Factory settings for a classic oil boiler with radiators in a moderately insulated house; one button puts the control settings back, another wipes the controller completely.
- Frost protection, pump anti-seize run, watchdog.

## Project status

| Part | Status |
|---|---|
| Control logic | 75 unit tests pass on the PC, including simulated heating cycles against a thermal model |
| Firmware on ESP32-WROOM-32 | Runs on the bench: boot, Wi-Fi setup portal, web interface, settings, over-the-air update, DHT11 |
| Firmware on ESP32-C6 | Builds and runs; used as a test board only |
| Simulation mode | Verified on hardware |
| MQTT / Home Assistant | Implemented; not yet verified against a live broker |
| Cabinet | Built and wired |
| Controlling the real boiler | **Not done yet.** The controller has not run the boiler; commissioning follows the dossier |

The version in this repository is therefore a pre-release. Treat it as a well-tested design that still has to prove itself on a boiler.

## How it fits together

```mermaid
flowchart LR
  subgraph S[Sensors]
    T1["4 × DS18B20<br/>boiler · tank · flow · return"]
    T2["DS18B20<br/>outdoor"]
    LV["A02YYUW<br/>oil level"]
    RH["DHT11<br/>boiler room"]
  end
  subgraph C[Controller cabinet]
    ESP["ESP32-WROOM-32"]
    K["Relay board<br/>K1 · K2 · K3"]
    OC["230 V optocouplers"]
  end
  subgraph B[Existing boiler cabinet]
    SW{{"Changeover switch<br/>I - 0 - II"}}
    OLD["Existing thermostats"]
    SAFE["Limiter LS1 + BRC"]
  end
  T1 --> ESP
  T2 --> ESP
  LV --> ESP
  RH --> ESP
  RT["Room thermostat contact"] --> OC --> ESP
  ESP --> K
  K -- "I" --> SW
  OLD -- "II" --> SW
  SW --> SAFE --> BUR["Burner"]
  SW --> P1["Heating pump"]
  SW --> P2["Hot-water pump"]
  ESP <-->|MQTT| HA["Home Assistant"]
  ESP -- "web interface" --> UI["Browser / phone"]
```

The controller only supplies three switched phases. A changeover switch in the existing boiler cabinet selects between the new controller (I), the old thermostats (II) and off (0), so there is always a way back. The safety thermostats sit after that switch and protect the boiler in both positions.

The firmware is split in two: a control core in plain C++ without any Arduino dependency, which is what the unit tests exercise, and a thin hardware layer around it. See [docs/architecture.md](docs/architecture.md).

## Hardware

| Part | Used here |
|---|---|
| Controller | ESP32-WROOM-32 dev board (38 pins) on a screw-terminal breakout |
| Outputs | 8-channel 5 V relay board, active low, 10 A contacts. Three channels used, the rest are spares |
| Inputs | 3-channel 230 V AC optocoupler module: room thermostat, auto/manual switch, burner fault |
| Temperature | 5 × DS18B20 (boiler, hot-water tank, flow, return, outdoor) on two 1-Wire buses |
| Oil level | A02YYUW ultrasonic sensor, "UART automatic" version |
| Boiler room | DHT11 temperature and humidity |
| Power | DIN-rail supply 230 V to 5 V |
| Safety | IMIT LS1 limiter with manual reset and IMIT BRC contact thermostat, in series with the burner |
| Cabinet | 3D-printed, 329 × 293 × 102 mm, with a metal DIN rail and a perforated mounting plate |

The complete bill of materials, the wiring diagrams, the terminal list, the order of work and the commissioning checklist are in the **installation dossier**:

**➡ [Installation dossier (Dutch)](https://j-delsinne.github.io/ESP32-Gasoil-Boiler-Controller/)**

The label that goes inside the cabinet lid shows the connection diagram and the terminal list at a glance:

![Connection diagram and terminal list](hardware/deksel-etiket.svg)

| Cabinet layout | Tank sensor on the tank neck |
|---|---|
| ![Cabinet with DIN rail and mounting plate](hardware/behuizingen/beelden/opbouw.png) | ![Cross-section of the tank sensor cap](hardware/behuizingen/beelden/tank_opbouw.png) |

All printable parts are generated by a Python script from one file of dimensions, [`hardware/behuizingen/maten.json`](hardware/behuizingen/maten.json). The STL files are in [`hardware/behuizingen/stl`](hardware/behuizingen/stl), already oriented for printing without supports.

### Pin assignment (ESP32-WROOM-32)

| Function | GPIO |
|---|---|
| Relay 1 burner · 2 heating pump · 3 hot-water pump · 4 spare | 25 · 26 · 27 · 13 |
| 1-Wire bus A: boiler, tank, flow, return | 32 |
| 1-Wire bus B: outdoor | 33 |
| DHT11 | 4 |
| Tank sensor (UART RX) | 16 |
| Inputs: room thermostat · auto/manual · burner fault | 34 · 35 · 36 |

## Web interface

| Heating curve | Oil tank |
|---|---|
| ![Heating page with the curve editor](docs/images/ui-verwarming.png) | ![Tank page with the strapping table](docs/images/ui-tank.png) |

| System | Phone |
|---|---|
| ![System page](docs/images/ui-systeem.png) | <img src="docs/images/ui-mobiel.png" alt="Overview page on a phone" width="300"> |

The interface is a single HTML file, [`web/index.html`](web/index.html), compressed into the firmware at build time. It follows the light or dark theme of your device. You can try it without any hardware:

```sh
node web/mock.mjs
# open http://localhost:8099
```

## Getting started

### 1. Set up the tools

You need Python 3.10 or newer. Everything else is installed into a local `.venv` folder.

**Windows (PowerShell)**

```powershell
git clone https://github.com/J-Delsinne/ESP32-Gasoil-Boiler-Controller.git
cd ESP32-Gasoil-Boiler-Controller
.\setup.ps1
```

**Linux / macOS**

```sh
git clone https://github.com/J-Delsinne/ESP32-Gasoil-Boiler-Controller.git
cd ESP32-Gasoil-Boiler-Controller
python3 -m venv .venv && . .venv/bin/activate
pip install -r requirements.txt
```

### 2. Run the tests

No hardware needed.

```powershell
.\test.ps1                        # Windows
```

```sh
pio test -e native -d firmware    # Linux / macOS
```

### 3. Flash the board

Connect the ESP32 over USB.

```powershell
.\flash.ps1                       # Windows: build, upload and open the serial console
```

```sh
pio run -e board -d firmware -t upload -t monitor    # Linux / macOS
```

Later updates can be uploaded from the browser, on the System page. Ready-built firmware files for that are attached to the [releases](https://github.com/J-Delsinne/ESP32-Gasoil-Boiler-Controller/releases).

### 4. First start

1. With no Wi-Fi configured, the controller opens an open hotspot called **Mazoutketel-setup**. Connect to it; the setup page opens by itself, otherwise browse to `http://192.168.4.1/setup`.
2. Pick your network and enter its password. The controller restarts and is then reachable at `http://mazoutketel.local`.
3. The firmware always starts in **shadow mode**: it measures and logs, but does not drive the relays. Assign the temperature sensors, check the readings, and only then switch shadow mode off.
4. On the System page, set a password for the interface and one for the emergency hotspot before you connect the controller to the boiler.

If the Wi-Fi later disappears for more than a minute, the hotspot comes back as an emergency entrance, this time protected with a password. Set your own on the System page; until you do, the default `mazoutketel` applies, and that default is public. The control logic keeps running regardless.

The bench test, the serial console commands and the full pin table are described in [docs/hardware.md](docs/hardware.md) (Dutch).

## Home Assistant

Enable MQTT on the System page and enter your broker. The controller announces itself through MQTT discovery and appears as one device with temperature sensors, burner and pump states, tank level, consumption and cost, plus controls for the operating mode, hot water, the heating curve and a **heat demand** switch that your own automations can drive for room-by-room heating.

Control logic always runs locally. If the broker or Home Assistant disappears, the last demand stays valid for a configurable time and then the reserve source takes over. Hot water and all safety functions never depend on Home Assistant.

Entities, topics and an example automation: [docs/home-assistant.md](docs/home-assistant.md) (Dutch).

## Repository layout

```
firmware/
  platformio.ini          build environments: native (tests), board (ESP32), c6 (test board)
  lib/control/src/        control core in plain C++: heating curve, burner, hot water, demand, tank, state machine
  src/                    application: configuration, network, web API, MQTT, history, simulation
  src/hal/                hardware layer: relays, temperature sensors, tank sensor, inputs
  test/test_control/      unit tests and simulated heating cycles
  tools/embed_web.py      packs web/index.html into the firmware
web/
  index.html              the web interface (single file)
  mock.mjs                stand-in server to try the interface without hardware
  schermafbeeldingen.mjs  regenerates the screenshots in docs/images
hardware/
  installatiedossier.html installation dossier: diagrams, parts, terminals, checklist (Dutch)
  deksel-etiket.html      printable label for the cabinet lid; generated by maak_etiket.py
  behuizingen/            3D models: generator script, dimensions, STL files and previews
docs/                     hardware notes, Home Assistant, architecture, API reference
setup.ps1 test.ps1 flash.ps1 maak-modellen.ps1   helper scripts for Windows
```

## Documentation

| Document | Language | Contents |
|---|---|---|
| [Installation dossier](https://j-delsinne.github.io/ESP32-Gasoil-Boiler-Controller/) | Dutch | Wiring diagrams, bill of materials, terminals and cables, cabinet, printing, order of work, checklist, commissioning |
| [hardware/LEESMIJ.md](hardware/LEESMIJ.md) | Dutch | Guide to the hardware folder and the printable parts |
| [docs/hardware.md](docs/hardware.md) | Dutch | Bench test, serial console, pin table, parts, safety notes |
| [docs/home-assistant.md](docs/home-assistant.md) | Dutch | MQTT setup, entities, example automation, topics |
| [docs/architecture.md](docs/architecture.md) | English | Firmware structure, state machine, safety behaviour, tests |
| [docs/api.md](docs/api.md) | English | REST API of the controller and the serial console |
| [CHANGELOG.md](CHANGELOG.md) | English | Release notes |

## Safety design

- **Mechanical safety stays in charge.** A limiter with manual reset (LS1) and a contact thermostat (BRC) are wired in series with the burner, after the changeover switch. They work in both switch positions and do not depend on software.
- **Fail-safe outputs.** The relays use their normally-open contacts and the outputs are open-drain. A reset, a crash or a power loss of the ESP32 drops all relays: boiler off.
- **A way back.** The changeover switch returns the installation to its original thermostats, even with the controller removed.
- **Local control.** Nothing depends on Wi-Fi, MQTT or Home Assistant.
- **Sensor faults stop the burner.** Without a valid boiler temperature the burner is blocked and a fault is shown.
- **A sensor is not believed blindly.** A reading only counts if it fits the previous one; a sensor whose value jumps is declared unreliable, and for the boiler sensor that means burner off. A boiler sensor that reads far below the flow sensor blocks the burner too. If the burner runs for four minutes without a pump and the boiler does not get warmer, the burner is locked until someone has checked and cleared the fault. The flow sensor acts as a second limit on the boiler temperature.
- **Software limits on top**, not instead: maximum boiler temperature, overheat handling that runs both pumps, hot-water charge time-out.
- **Shadow mode by default** on a fresh installation.

The reasoning behind these choices, including why the limiter is mandatory when a printed-circuit relay switches the burner directly, is in the dossier and in [docs/hardware.md](docs/hardware.md).

## Contributing

Issues and pull requests are welcome. Please read [CONTRIBUTING.md](CONTRIBUTING.md) first; in short: keep the control core free of Arduino code, add a test for every change in behaviour, and make sure `pio test -e native` passes.

## License

[MIT](LICENSE). The firmware uses these libraries, each under its own license: [OneWire](https://github.com/PaulStoffregen/OneWire), [OneWireNg](https://github.com/pstolarz/OneWireNg), [DallasTemperature](https://github.com/milesburton/Arduino-Temperature-Control-Library), [DHT sensor library for ESPx](https://github.com/beegee-tokyo/DHTesp), [ArduinoJson](https://github.com/bblanchon/ArduinoJson) and [PubSubClient](https://github.com/knolleary/pubsubclient).

The heating-curve formulas follow the description in the [VICUS knowledge base](https://vicus-software.com/en/knowledge/plant-engineering/heating-curves/).
