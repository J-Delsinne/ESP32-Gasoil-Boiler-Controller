#pragma once
#include <cmath>
#include <cstdint>

// Regelkern van de mazoutketel-sturing. Bewust zonder Arduino-afhankelijkheden,
// zodat alles op de pc getest kan worden.
//
// Naamgeving: "boiler" = de mazoutketel, "dhw" = het sanitair buffervat,
// "ch" = het CV-circuit.
namespace control {

// Monotone tijd in seconden sinds opstart.
typedef uint32_t Seconds;

// Een ontbrekende of defecte sensor wordt doorgegeven als NAN.
inline bool validTemp(float t) { return !std::isnan(t) && t > -50.0f && t < 150.0f; }

inline float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }

}  // namespace control
