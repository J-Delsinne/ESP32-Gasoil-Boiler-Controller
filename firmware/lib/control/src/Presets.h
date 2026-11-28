#pragma once
#include "Controller.h"

namespace control {

// Fabrieksinstellingen: een vertrekpunt voor een klassieke mazoutketel (aan/uit, niet
// condenserend) met radiatoren, in een matig geïsoleerde woning uit de jaren 80.
// Het blijft een vertrekpunt: de stooklijn stel je daarna af op het huis.
//
//  - Niet-lineaire stooklijn met radiatorexponent 1,3: ongeveer 75 graden bij -10 buiten en
//    62 graden bij 0. Steil, want hoe slechter de isolatie, hoe steiler de lijn; en de manuele
//    mengkraan mengt er nog retourwater bij.
//  - De ketel wordt nooit onder 60 graden gevraagd en schakelt met 8 graden verschil. Hij
//    pendelt dan tussen 52 en 60 graden, boven het dauwpunt van de rookgassen van stookolie
//    (45 tot 50 graden), zodat er geen condens in de ketel komt.
//  - Lange brandtijden: minstens 4 minuten aan en 6 minuten rust, dus hoogstens 6 starts per
//    uur. Een mazoutbrander brandt pas na enkele minuten zuiver.
//  - De CV-pomp start pas vanaf 50 graden, zodat koud retourwater de ketel niet afkoelt.
//  - Warm water zonder voorrang: de ketel bedient het buffervat en de verwarming tegelijk.
//
// Wat hier niet genoemd wordt, houdt de standaardwaarde uit de regelkern.
inline Settings factorySettings() {
  Settings s;
  s.mode = Mode::Auto;

  s.curve.type = CurveType::NonLinear;
  s.curve.slope = 1.6f;
  s.curve.level = 30.0f;
  s.curve.heatLimit = 18.0f;
  s.curve.designOutdoor = -10.0f;
  s.curve.exponent = 1.3f;
  s.curve.shift = 0.0f;
  s.curve.minTarget = 60.0f;
  s.curve.maxTarget = 80.0f;

  s.burner.hysteresis = 8.0f;
  s.burner.maxTemp = 85.0f;
  s.burner.minOn = 240;
  s.burner.minOff = 360;

  s.dhw.enabled = true;
  s.dhw.setpoint = 55.0f;
  s.dhw.ecoSetpoint = 40.0f;
  s.dhw.hysteresis = 7.0f;
  s.dhw.boilerBoost = 15.0f;
  s.dhw.priority = false;
  s.dhw.maxChargeTime = 45 * 60;
  s.dhw.legionellaEnabled = true;
  s.dhw.legionellaTemp = 62.0f;

  s.summerOutdoorTemp = 18.0f;
  s.chPumpReleaseTemp = 50.0f;
  s.postRun = 300;
  return s;
}

// Zet de regeling terug op de fabriekswaarden, maar laat staan wat bij de installatie hoort:
// de tank en de keuze van de bron voor de CV-vraag.
inline void resetRegulation(Settings& s) {
  Settings f = factorySettings();
  f.tank = s.tank;
  f.demand.mode = s.demand.mode;
  f.demand.fallback = s.demand.fallback;
  s = f;
}

}  // namespace control
