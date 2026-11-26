#pragma once
#include "Types.h"

namespace control {

// Stooklijn: de gewenste keteltemperatuur in functie van de buitentemperatuur.
// Drie vormen, kiesbaar in de interface:
//
//   Manual     rechte tussen twee zelf gekozen punten.
//   Linear     T = level + slope * (heatLimit - buiten)
//   NonLinear  T = level + slope * (heatLimit - designOutdoor) * x^(1/exponent)
//              met x = (heatLimit - buiten) / (heatLimit - designOutdoor)
//
// De niet-lineaire vorm volgt de warmteafgifte van radiatoren: ze loopt door
// dezelfde twee eindpunten als de lineaire (stookgrens en ontwerppunt), maar
// stookt daartussen warmer. Exponent 1,3 is gebruikelijk voor radiatoren,
// 1,1 voor vloerverwarming; bij 1,0 valt ze samen met de lineaire vorm.
//
// Elke vorm krijgt daarna de parallelverschuiving en wordt begrensd. De
// ondergrens beschermt de ketel tegen condensatie.
enum class CurveType : uint8_t { Manual, Linear, NonLinear };

struct CurveSettings {
  CurveType type = CurveType::Manual;

  // Manual
  float outdoorCold = -10.0f;  // koudste punt van de lijn
  float targetCold = 75.0f;    // keteltemperatuur bij outdoorCold
  float outdoorWarm = 18.0f;   // warmste punt van de lijn
  float targetWarm = 40.0f;    // keteltemperatuur bij outdoorWarm

  // Linear en NonLinear
  float slope = 1.6f;          // helling in K per K
  float level = 30.0f;         // keteltemperatuur bij de stookgrens (voetpunt)
  float heatLimit = 18.0f;     // stookgrens: buitentemperatuur waarbij de lijn begint
  // Alleen NonLinear
  float designOutdoor = -10.0f;  // ontwerp-buitentemperatuur
  float exponent = 1.3f;         // radiatorexponent

  // Alle vormen
  float shift = 0.0f;          // parallelverschuiving
  float minTarget = 55.0f;     // minimale keteltemperatuur
  float maxTarget = 80.0f;     // maximale keteltemperatuur
};

// De lijn zonder begrenzing, met verschuiving.
inline float curveRaw(const CurveSettings& s, float outdoor) {
  float v;
  switch (s.type) {
    case CurveType::Linear:
      v = s.level + s.slope * (s.heatLimit - outdoor);
      break;
    case CurveType::NonLinear: {
      float span = s.heatLimit - s.designOutdoor;
      float x = span > 0.0f ? (s.heatLimit - outdoor) / span : 0.0f;
      float n = s.exponent >= 1.0f ? s.exponent : 1.0f;
      // Boven de stookgrens loopt de lijn recht door, zodat ze niet knikt.
      float shape = x > 0.0f ? std::pow(x, 1.0f / n) : x;
      v = s.level + s.slope * span * shape;
      break;
    }
    case CurveType::Manual:
    default: {
      float span = s.outdoorWarm - s.outdoorCold;
      float t = span > 0.0f ? clampf((outdoor - s.outdoorCold) / span, 0.0f, 1.0f) : 0.0f;
      v = s.targetCold + t * (s.targetWarm - s.targetCold);
      break;
    }
  }
  return v + s.shift;
}

inline float curveTarget(const CurveSettings& s, float outdoor) {
  return clampf(curveRaw(s, outdoor), s.minTarget, s.maxTarget);
}

}  // namespace control
