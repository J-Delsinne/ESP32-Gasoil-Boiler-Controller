#pragma once
#include "Types.h"

namespace control {

// Table: een peiltabel met eigen punten (hoogte -> liters), voor tanks waarvan
// de inhoud niet evenredig is met de hoogte, zoals kunststof tanks met inkepingen.
enum class TankShape : uint8_t { Rectangular, HorizontalCylinder, Table };

enum class TankSensor : uint8_t { None, Ultrasonic, Hydrostatic };

struct TankPoint {
  float cm;      // vloeistofhoogte
  float liters;  // inhoud bij die hoogte
};

struct TankSettings {
  static const uint8_t kMaxPoints = 12;
  TankSensor sensor = TankSensor::None;
  TankShape shape = TankShape::Rectangular;
  TankPoint table[kMaxPoints] = {};  // oplopend gesorteerd op hoogte
  uint8_t tableCount = 0;
  // Dompelsonde (4-20 mA):
  float probeRangeCm = 200.0f;    // meetbereik in cm waterkolom bij 20 mA
  float probeOffsetCm = 0.0f;     // hoogte van de sonde boven de tankbodem
  float fuelDensity = 0.84f;      // mazout is lichter dan water
  float capacityLiters = 2000.0f;
  float heightCm = 150.0f;        // inwendige hoogte (of diameter bij een liggende cilinder)
  float sensorOffsetCm = 0.0f;    // afstand tussen sensor en het niveau van een volle tank
  float lowWarningPct = 15.0f;
};

// Liters volgens de peiltabel: rechte stukken tussen de punten. Onder het eerste
// punt wordt vanaf een lege tank gerekend, boven het laatste blijft de inhoud gelijk.
inline float tankLitersFromTable(const TankSettings& s, float levelCm) {
  float prevCm = 0.0f, prevLiters = 0.0f;
  for (uint8_t i = 0; i < s.tableCount && i < TankSettings::kMaxPoints; i++) {
    const TankPoint& p = s.table[i];
    if (levelCm <= p.cm) {
      float span = p.cm - prevCm;
      if (span <= 0.0f) return p.liters;
      return prevLiters + (levelCm - prevCm) / span * (p.liters - prevLiters);
    }
    prevCm = p.cm;
    prevLiters = p.liters;
  }
  return prevLiters;
}

// Vulgraad 0..1 bij een vloeistofhoogte in cm.
inline float tankFillFraction(const TankSettings& s, float levelCm) {
  if (s.heightCm <= 0.0f || std::isnan(levelCm)) return NAN;
  float h = clampf(levelCm, 0.0f, s.heightCm);
  if (s.shape == TankShape::Table && s.tableCount > 0 && s.capacityLiters > 0.0f) {
    return clampf(tankLitersFromTable(s, h) / s.capacityLiters, 0.0f, 1.0f);
  }
  if (s.shape != TankShape::HorizontalCylinder) return h / s.heightCm;
  // Liggende cilinder: oppervlakte van het cirkelsegment.
  const float kPi = 3.14159265f;
  float r = s.heightCm / 2.0f;
  float seg = r * r * std::acos((r - h) / r) - (r - h) * std::sqrt(2.0f * r * h - h * h);
  return clampf(seg / (kPi * r * r), 0.0f, 1.0f);
}

inline float tankLiters(const TankSettings& s, float levelCm) {
  return tankFillFraction(s, levelCm) * s.capacityLiters;
}

// Ultrasone sensor bovenop de tank: gemeten afstand tot het oppervlak -> vloeistofhoogte.
inline float tankLevelFromDistance(const TankSettings& s, float distanceCm) {
  return clampf(s.heightCm - (distanceCm - s.sensorOffsetCm), 0.0f, s.heightCm);
}

// Hydrostatische dompelsonde op de bodem: stroom 4-20 mA -> vloeistofhoogte.
// Buiten 3,5-21 mA is er een draadbreuk of kortsluiting: NAN.
inline float tankLevelFromCurrent(const TankSettings& s, float milliAmp) {
  if (std::isnan(milliAmp) || milliAmp < 3.5f || milliAmp > 21.0f) return NAN;
  if (s.fuelDensity <= 0.0f) return NAN;
  float waterCm = clampf((milliAmp - 4.0f) / 16.0f, 0.0f, 1.0f) * s.probeRangeCm;
  return clampf(waterCm / s.fuelDensity + s.probeOffsetCm, 0.0f, s.heightCm);
}

// Geschat verbruik uit de branderlooptijd en het sproeierdebiet.
inline float burnerLitersUsed(uint32_t runSeconds, float nozzleLitersPerHour) {
  return (float)runSeconds / 3600.0f * nozzleLitersPerHour;
}

}  // namespace control
