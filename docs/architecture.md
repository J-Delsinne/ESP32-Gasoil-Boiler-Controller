# Firmware architecture

The firmware is a PlatformIO project in [`firmware/`](../firmware). It is split into a control core that knows nothing about hardware and an application layer that connects that core to the ESP32.

```
firmware/
  lib/control/src/     control core: plain C++17, no Arduino, unit-tested on the PC
  src/                 application: settings, network, web API, MQTT, history, simulation
  src/hal/             hardware layer: relays, temperature sensors, tank sensor, inputs
  test/test_control/   Unity tests, run with `pio test -e native`
```

## Build environments

| Environment | Purpose |
|---|---|
| `native` | Compiles the control core and its tests for the PC. No hardware needed |
| `board` | ESP32-WROOM-32, the real hardware. Arduino core 3.3, platform `espressif32@8.0.0` |
| `c6` | ESP32-C6, a test board. Same firmware with other pins and the OneWireNg library, because OneWire does not build for this chip |

The partition table is `min_spiffs.csv`: 1.9 MB of program space and still two application slots, so updating over Wi-Fi keeps working. The web interface is not on a file system: `tools/embed_web.py` compresses [`web/index.html`](../web/index.html) into `src/web_index.h` before every build.

## Control core

Everything in `lib/control/src` is pure logic with explicit inputs and outputs. Time is passed in as a number of seconds, so the tests can run hours of operation in milliseconds.

| File | Responsibility |
|---|---|
| `HeatingCurve.h` | Boiler target from the outdoor temperature. Three curve types: manual two-point, linear, non-linear with a radiator exponent. Clamped between a minimum and a maximum target |
| `BurnerControl` | On/off with hysteresis around the target, minimum on and off times, counts starts and run time |
| `DhwControl` | Hot-water charging: setpoint and hysteresis, schedule, legionella setpoint, maximum charge time with lock-out |
| `DemandSource` | Decides whether there is a heating demand, from Home Assistant, the room sensor or the thermostat contact, with a fallback when the chosen source goes silent |
| `TankLevel.h` | Converts a distance or a pressure reading into litres for a rectangular tank, a horizontal cylinder or a strapping table; estimates consumption from burner run time |
| `Schedule.h` | Weekly time schedules |
| `Sanitize.h` | Clamps every setting to a safe range before it is used |
| `Controller` | The state machine that ties it all together |
| `PlantSim.h` | A small thermal model of boiler, heating circuit and hot-water tank, shared by the tests and the simulation mode |
| `A02Parser.h` | Parses the serial frames of the ultrasonic tank sensor |

### One control step

`Controller::update(settings, inputs)` is called once per second and returns the three outputs (burner, heating pump, hot-water pump), the state, the boiler target and a fault bitmask. In order, it:

1. Flags sensor faults and a burner lock-out.
2. Returns immediately in state **Manual** if the auto/manual switch says the old thermostats are in charge.
3. Blocks everything in state **Fault** if there is no valid boiler temperature.
4. Handles **overheat**: burner off and both pumps on to carry heat away, until the boiler has cooled 10 K.
5. Updates summer mode from the outdoor temperature, with hysteresis.
6. Asks `DemandSource` whether heating is wanted.
7. Updates frost protection, which also works in mode Off.
8. Asks `DhwControl` whether the tank must be charged. This does not depend on the heating demand.
9. Takes the highest of all active targets: hot-water setpoint plus a boost, the heating curve, or the minimum target during frost protection.
10. Lets `BurnerControl` switch the burner against that target.
11. Runs the pumps: the hot-water pump only while the boiler is warmer than the tank, the heating pump only once the boiler is above its release temperature, and a pump overrun into the last consumer when demand ends.
12. Exercises a pump that has not run for a week.

### States

```mermaid
stateDiagram-v2
  [*] --> Standby
  Standby --> DhwCharge: tank below setpoint
  Standby --> Heating: heating demand
  Standby --> Frost: boiler or room near freezing
  DhwCharge --> Heating: tank charged, demand remains
  Heating --> DhwCharge: tank needs heat (priority)
  DhwCharge --> PostRun: demand ended
  Heating --> PostRun: demand ended
  PostRun --> Standby: overrun time elapsed
  Frost --> Standby: temperatures recovered
  Standby --> Off: mode set to Off
  Off --> Standby: mode set to Auto or hot water only
  Standby --> Manual: switch on Manual
  Manual --> Standby: switch on Auto
  Standby --> Fault: boiler sensor lost, overheat or burner lock-out
  Fault --> Standby: cause gone
```

The state is a summary for the interface; it is derived from the conditions above on every step rather than stored, so the controller cannot get stuck in a state.

### Faults

| Fault | Effect |
|---|---|
| Boiler sensor | Burner blocked, everything off |
| Hot-water sensor | Hot water disabled |
| Outdoor sensor | A fixed fallback temperature is used for the curve |
| Burner lock-out | Reported; state Fault |
| Overheat | Burner off, both pumps on |
| Demand fallback | The chosen demand source is silent; the reserve source is used |
| Hot-water time-out | The tank did not reach temperature within the maximum charge time; charging pauses |

## Application layer

`src/main.cpp` owns the main loop. Every pass it services the relays, the sensors, the inputs, the serial console, the network, the web server and MQTT. Once per second it runs one control step, either on the real measurements or, in simulation mode, on the thermal model.

| File | Responsibility |
|---|---|
| `AppConfig.h` | All settings as one JSON document in non-volatile storage; conversion to and from the settings structures; every value passes through `Sanitize` |
| `Net.h` | Wi-Fi station, the setup hotspot with captive portal, the protected fallback hotspot, mDNS (`mazoutketel.local`), network time |
| `WebApi.cpp` | The web server: serves the interface and the JSON API. See [api.md](api.md) |
| `Mqtt.cpp` | MQTT client with Home Assistant discovery. See [home-assistant.md](home-assistant.md) |
| `History.h` | Ring buffer with 24 hours of boiler, tank and outdoor temperatures, one sample per minute |
| `Usage.h` | Burner run time per day, month and year, for the consumption figures |
| `Sim.h` | State of the simulation mode |
| `hal/Relays.h` | Open-drain, active-low relay outputs with a test pulse |
| `hal/TempSensors.h` | DS18B20 sensors on two buses; which sensor has which role is stored by address |
| `hal/TankSensor.h` | A02YYUW on a UART, with a median filter |
| `hal/Inputs.h` | Optocoupler inputs with a hold time, so the 50 Hz ripple does not flicker; polarity configurable |

### Shadow mode and simulation

Two switches decide whether a control decision reaches the relays:

- **Shadow mode** (on by default): the control step runs on the real sensors, the interface shows what it would do, the relays stay off. A relay can still be pulsed for two seconds to test the wiring.
- **Simulation mode**: the control step runs on `PlantSim` instead of the sensors. The relays always stay off, and burner hours from the simulation are shown but never stored.

### Safety behaviour in the firmware

- Relay pins are configured as open-drain and written high before they become outputs, so a relay cannot pull in during start-up.
- A task watchdog of 15 seconds restarts the ESP32 if the main loop hangs. A restart drops all relays.
- During a firmware upload all relays are switched off first.
- The control step never depends on the network: Wi-Fi, MQTT and the web server only read and write settings and status.

These come on top of the hardware safety chain described in the installation dossier; they do not replace it.

## Tests

`pio test -e native` builds the control core for the PC and runs 45 tests in three groups:

| File | What it covers |
|---|---|
| `test_units.cpp` | Heating curve shapes and limits, burner hysteresis and timers, hot-water logic, demand sources and fallback, tank volume for every tank shape and both sensor types, the A02YYUW frame parser, schedules |
| `test_controller.cpp` | The state machine: hot water without heating demand, priority, pump release, overrun, summer mode, frost, overheat, sensor faults, the manual switch, pump anti-seize, clamping of settings |
| `test_simulation.cpp` | Longer runs against the thermal model: a summer day with hot water only, a winter day, and a sensor failing in the middle of a run |

The same tests run on every push in GitHub Actions, together with a build of the firmware for both boards.
