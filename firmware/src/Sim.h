#pragma once
#include <Arduino.h>

#include "Controller.h"
#include "PlantSim.h"

// Wat de interface en Home Assistant te zien krijgen: de echte sensoren, of in
// simulatiemodus de nagebootste ketel.
struct Live {
  float boiler = NAN;
  float dhw = NAN;
  float flow = NAN;
  float ret = NAN;
  float outdoor = NAN;
  float tankDistance = NAN;  // cm tot het vloeistofoppervlak
};

// Simulatiemodus: de regeling rekent met een nagebootste ketel in plaats van met
// de sensoren. De relais worden dan nooit gestuurd, en de echte tellers
// (branderuren, verbruik) blijven ongemoeid.
struct Sim {
  bool active = false;
  control::PlantSim plant;
  control::Controller controller;   // eigen regelaar, los van de echte
  control::Seconds now = 0;         // gesimuleerde tijd
  control::Seconds tapUntil = 0;
  uint8_t speed = 1;                // gesimuleerde seconden per echte seconde
  float roomSetpoint = 20.5f;       // nagebootste kamerthermostaat
  bool thermostat = false;
  float tankLevelCm = 0.0f;
};
