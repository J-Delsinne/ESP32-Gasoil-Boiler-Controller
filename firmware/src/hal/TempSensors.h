#pragma once
#include <Arduino.h>
#include <DallasTemperature.h>
#include <OneWire.h>
#include <Preferences.h>

#include "../Pins.h"

// DS18B20-sensoren. Bus A draagt de vier watersensoren; welke sensor welke rol
// heeft, wordt per adres bewaard. Bus B draagt alleen de buitensensor.
class TempSensors {
 public:
  enum Role : uint8_t { Boiler, Dhw, Flow, Return, RoleCount };

  void begin() {
    busA_.begin();
    busB_.begin();
    busA_.setWaitForConversion(false);
    busB_.setWaitForConversion(false);
    Preferences p;
    p.begin("sens", true);
    for (uint8_t r = 0; r < RoleCount; r++) {
      has_[r] = p.getBytes(key(r), addr_[r], 8) == 8;
      value_[r] = NAN;
      fails_[r] = 0;
    }
    p.end();
    value_[RoleCount] = NAN;
    fails_[RoleCount] = 0;
  }

  void loop() {
    uint32_t now = millis();
    if (!pending_ && now - lastRequest_ >= 2000) {
      busA_.requestTemperatures();
      busB_.requestTemperatures();
      pending_ = true;
      lastRequest_ = now;
    } else if (pending_ && now - lastRequest_ >= 800) {
      pending_ = false;
      for (uint8_t r = 0; r < RoleCount; r++) {
        store(r, has_[r] ? busA_.getTempC(addr_[r]) : DEVICE_DISCONNECTED_C);
      }
      store(RoleCount, busB_.getTempCByIndex(0));
    }
  }

  float get(Role r) const { return value_[r]; }
  float outdoor() const { return value_[RoleCount]; }
  bool assigned(Role r) const { return has_[r]; }

  // Voor de console: sensoren op bus A opnieuw zoeken en oplijsten.
  uint8_t scan() {
    busA_.begin();
    busA_.setWaitForConversion(false);
    return busA_.getDeviceCount();
  }
  bool addressAt(uint8_t index, DeviceAddress out) { return busA_.getAddress(out, index); }
  float tempOf(DeviceAddress a) { return busA_.getTempC(a); }

  // Rol van een sensoradres, of -1 als het adres aan niets is toegewezen.
  int roleOf(const DeviceAddress a) const {
    for (uint8_t r = 0; r < RoleCount; r++) {
      if (has_[r] && memcmp(addr_[r], a, 8) == 0) return r;
    }
    return -1;
  }

  bool assign(Role r, uint8_t index) {
    DeviceAddress a;
    if (!busA_.getAddress(a, index)) return false;
    memcpy(addr_[r], a, 8);
    has_[r] = true;
    Preferences p;
    p.begin("sens", false);
    p.putBytes(key(r), a, 8);
    p.end();
    return true;
  }

 private:
  static const char* key(uint8_t r) {
    static const char* keys[] = {"a0", "a1", "a2", "a3"};
    return keys[r];
  }

  // Een enkele mislukte meting houdt de vorige waarde; na drie op rij is de sensor weg.
  void store(uint8_t i, float raw) {
    bool ok = raw > -55.0f && raw < 125.0f;
    // 85,0 is ook de waarde die een DS18B20 geeft na een spanningsdip.
    if (ok && raw == 85.0f && (isnan(value_[i]) || fabsf(value_[i] - 85.0f) > 5.0f)) ok = false;
    if (ok) {
      value_[i] = raw;
      fails_[i] = 0;
    } else if (fails_[i] < 3 && ++fails_[i] >= 3) {
      value_[i] = NAN;
    }
  }

  OneWire wireA_{PIN_ONEWIRE_A};
  OneWire wireB_{PIN_ONEWIRE_B};
  DallasTemperature busA_{&wireA_};
  DallasTemperature busB_{&wireB_};
  DeviceAddress addr_[RoleCount];
  bool has_[RoleCount];
  float value_[RoleCount + 1];
  uint8_t fails_[RoleCount + 1];
  uint32_t lastRequest_ = 0;
  bool pending_ = false;
};
