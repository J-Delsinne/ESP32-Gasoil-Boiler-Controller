#pragma once
#include "Controller.h"

namespace control {

// Eenvoudig thermisch model van de installatie (vermogens in kW, capaciteiten in kJ/K).
// Geen exacte kopie van de echte ketel: het dient om de regeling te testen en om
// de simulatiemodus van de firmware te voeden.
struct PlantSim {
  float boiler = 20.0f;   // keteltemperatuur
  float dhw = 45.0f;      // buffervat
  float room = 19.0f;     // woning
  float outdoor = 5.0f;
  float tapKw = 0.0f;     // warmwaterafname

  void step(const Outputs& o, float dt) {
    float qBurner = o.burner ? 25.0f : 0.0f;
    float qCh = o.chPump ? 0.30f * (boiler - room) : 0.0f;
    float qDhw = o.dhwPump ? 1.0f * (boiler - dhw) : 0.0f;
    float qLoss = 0.01f * (boiler - 15.0f);
    boiler += (qBurner - qCh - qDhw - qLoss) * dt / 300.0f;
    dhw += (qDhw - 0.002f * (dhw - 15.0f) - tapKw) * dt / 627.0f;
    room += (qCh - 0.25f * (room - outdoor)) * dt / 20000.0f;
  }

  // Aanvoer en retour van het CV-circuit, afgeleid van de keteltemperatuur.
  float flowTemp(const Outputs& o) const { return o.chPump ? boiler - 3.0f : room + 6.0f; }
  float returnTemp(const Outputs& o) const { return o.chPump ? boiler - 14.0f : room + 3.0f; }
};

}  // namespace control
