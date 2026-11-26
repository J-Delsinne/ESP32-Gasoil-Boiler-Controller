#pragma once
#include <Arduino.h>

// Instellingen van de hardware. Worden samen met de rest bewaard (zie AppConfig.h).
struct HwConfig {
  // Schaduwmodus: de regeling rekent en logt, maar stuurt de relais niet.
  // Standaard aan, zodat een vers geflashte ESP nooit ongevraagd de ketel bedient.
  bool shadow = true;
  // Simulatie: rekenen met een nagebootste ketel. De relais blijven dan altijd uit.
  bool simulation = false;
  bool thermostatInput = false;  // kamerthermostaat aangesloten op de optocoupler
  bool autoSwitchInput = false;  // schakelaar Auto/Manueel aangesloten
  bool faultInput = false;       // branderstoring aangesloten
  // De meeste optocouplermodules trekken hun uitgang laag bij 230 V op de ingang.
  // Doet de module het omgekeerd, dan staat dit aan.
  bool inputsActiveHigh = false;
  uint8_t burnerRelay = 0;       // relaiskanaal (0 = kanaal 1) per functie
  uint8_t chPumpRelay = 1;
  uint8_t dhwPumpRelay = 2;
};
