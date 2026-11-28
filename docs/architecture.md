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
| `SensorGuard.h` | Monitors one temperature sensor: passes a reading only if it fits the previous one, and declares a sensor that keeps jumping unreliable |
| `Presets.h` | The factory preset, and the reset of the control settings that leaves the installation settings alone |
| `Controller` | The state machine that ties it all together |
| `PlantSim.h` | A small thermal model of boiler, heating circuit and hot-water tank, shared by the tests and the simulation mode |
| `A02Parser.h` | Parses the serial frames of the ultrasonic tank sensor |

### One control step

`Controller::update(settings, inputs)` is called once per second and returns the three outputs (burner, heating pump, hot-water pump), the state, the boiler target and a fault bitmask. It also returns a set of explanation fields (remaining overrun, burner minimum run and rest time, whether heating is requested and what blocks it, which hot-water setpoint applies); these only inform the interface and never feed back into the control. In order, it:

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
| Boiler sensor unreliable | The reading jumps: burner blocked, everything off, until the sensor has been calm for five minutes |
| Boiler sensor does not match | The boiler reads 25 K or more below the flow: burner blocked, locked after a minute |
| Boiler does not heat up | The burner ran four minutes without a pump and the reading did not rise 2 K: burner locked until the fault is cleared by hand |
| Overheat | Burner off, both pumps on. The flow sensor counts too |
| Demand fallback | The chosen demand source is silent; the reserve source is used |
| Hot-water time-out | The tank did not reach temperature within the maximum charge time; charging pauses |

### Factory preset

A new controller, and one that is reset, starts from `factorySettings()` in `Presets.h`. The preset is a starting point for a classic on/off oil boiler with radiators in a moderately insulated house from the 1980s; the curve still has to be tuned to the house.

| Setting | Value | Reason |
|---|---|---|
| Heating curve | Non-linear, slope 1.6, level 30, radiator exponent 1.3, design outdoor temperature -10 °C | Steep, because poor insulation needs a high flow temperature. About 75 °C at -10 °C outside and 62 °C at 0 °C |
| Boiler target | 60 to 80 °C, software maximum 85 °C | With the hysteresis below, the boiler cycles between 52 and 60 °C at its lowest, above the flue-gas dew point of heating oil (45 to 50 °C) |
| Burner | Hysteresis 8 K, at least 4 minutes on and 6 minutes off | Long burns and at most 6 starts per hour; an oil burner only burns cleanly after a few minutes |
| Heating pump | Released from 50 °C, overrun 5 minutes | Cold return water must not cool the boiler below the dew point |
| Summer limit | 18 °C outside | |
| Hot water | 55 °C (eco 40 °C), hysteresis 7 K, boiler 15 K above the tank, no priority, at most 45 minutes per charge | The boiler serves the tank and the heating at the same time |
| Legionella | Weekly, 62 °C | |

`resetRegulation()` applies the preset but keeps the tank and the choice of demand source. The application layer adds to that: it clears both schedules and keeps relays, inputs, name, passwords and network settings. A full wipe erases the non-volatile storage instead and restarts.

### Sensor monitoring

A DS18B20 with a bad contact or a defect can keep answering with valid messages that carry a wrong temperature. On 28 November 2026 the boiler sensor of the first installation did exactly that: every reading a different value between -53 and +111 °C. Each value was inside the sensor's range, so the controller followed it, started the frost protection in mode Off and fired the burner without a pump. Later the same sensor settled on a calm but wrong 9 °C while the flow pipe next to it was at 64 °C. Four layers now stand between a sensor and the burner.

**1. A reading must fit the previous one** (`SensorGuard`, one per sensor, applied in `main.cpp` before the control step).

| Situation | Result |
|---|---|
| The reading differs at most 2 K, plus 0.5 K per second since the last good one | Accepted. A real boiler changes far slower |
| One reading jumps | The previous value stays valid for at most 15 seconds |
| The reading stays off for 15 seconds, or jumps a third time within 10 minutes | Sensor unreliable: the control gets no value |
| Unreliable | Trusted again only after five minutes of calm readings |
| Start-up, or the sensor was gone | Thirty seconds of calm readings first |

For the boiler sensor "no value" means burner off (fault *Boiler sensor unreliable*); for the tank sensor hot water off; for the outdoor sensor the fixed fallback temperature. The flow sensor sits on a pipe and changes faster, so it gets wider limits (10 K plus 3 K per second). The interface, the history and Home Assistant keep showing the raw readings, so you can see what the sensor says.

**2. The boiler cannot be much colder than its own flow** (`Controller`). The water in the flow pipe comes from the boiler. If the boiler sensor reads 25 K or more below the flow sensor, it is not measuring the boiler: the burner is blocked at once (fault *Boiler sensor does not match*), and if the difference lasts a minute the fault locks. This catches what the first layer cannot: a sensor that is calm but wrong. It needs a working flow sensor and a flow pipe that is still warm.

**3. A burning burner must heat the boiler** (`Controller`). While the burner is on and no pump runs, the boiler reading must rise at least 2 K every four minutes, measured on a slow average so that noise does not count as heating. If it does not, the sensor is not measuring the boiler (slipped out of its pocket, bad thermal contact) or the burner is not burning. The burner is then locked. The check is skipped in shadow mode, where the old thermostats run the boiler.

**4. The flow sensor is a second limit.** The control never regulates on it, but if the flow reaches the maximum boiler temperature the burner stops, and at the overheat temperature the overheat handling starts, whatever the boiler sensor says and even when there is no usable boiler sensor.

A locked fault (layers 2 and 3) also blocks the frost protection. It stays until someone clears it in the interface, with `POST /api/fault-reset` or with `storing wissen` on the console. A restart clears it as well.

The limits are fixed in the firmware (`GuardSettings`, `SafetySettings`). They were chosen with a wide margin around the fastest change seen on the real boiler (6.5 K per minute), but they have not yet run through a heating season.

## Application layer

`src/main.cpp` owns the main loop. Every pass it services the relays, the sensors, the inputs, the serial console, the network, the web server and MQTT. Once per second it runs one control step, either on the real measurements or, in simulation mode, on the thermal model.

| File | Responsibility |
|---|---|
| `AppConfig.h` | All settings as one JSON document in non-volatile storage; conversion to and from the settings structures; every value passes through `Sanitize` |
| `Net.h` | Wi-Fi station, the setup hotspot with captive portal, the protected fallback hotspot, mDNS (`mazoutketel.local`), network time |
| `WebApi.cpp` | The web server: serves the interface and the JSON API. See [api.md](api.md) |
| `Mqtt.cpp` | MQTT client with Home Assistant discovery. See [home-assistant.md](home-assistant.md) |
| `Explain.cpp` | Turns the explanation fields of the control core into short Dutch sentences for Home Assistant and the serial console |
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
- A sensor reading reaches the control step only through the sensor monitoring described above.
- The control step never depends on the network: Wi-Fi, MQTT and the web server only read and write settings and status.

These come on top of the hardware safety chain described in the installation dossier; they do not replace it.

## Tests

`pio test -e native` builds the control core for the PC and runs 75 tests in four groups:

| File | What it covers |
|---|---|
| `test_units.cpp` | Heating curve shapes and limits, burner hysteresis and timers, hot-water logic, demand sources and fallback, tank volume for every tank shape and both sensor types, the A02YYUW frame parser, schedules |
| `test_controller.cpp` | The state machine: hot water without heating demand, priority, pump release, overrun, summer mode, frost, overheat, sensor faults, the manual switch, pump anti-seize, clamping of settings, the explanation fields (countdowns, why heating is blocked, which hot-water setpoint applies), and the factory preset (within limits, above the dew point, heating and hot water together, reset keeps the installation) |
| `test_simulation.cpp` | Longer runs against the thermal model: a summer day with hot water only, a winter day, and a sensor failing in the middle of a run |
| `test_safety.cpp` | The sensor monitoring: a heating boiler passes, one wrong reading is bridged, the readings recorded during the real failure are rejected within half a minute and never fire the burner (the same readings without monitoring do), a calm but wrong boiler reading is caught by the comparison with the flow, the heat-rise check locks, is not fooled by noise and can be cleared, the flow sensor as second limit |

The same tests run on every push in GitHub Actions, together with a build of the firmware for both boards.
