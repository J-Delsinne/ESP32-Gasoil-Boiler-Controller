#pragma once
#include <Arduino.h>

// Pintoewijzing, zie docs/hardware.md.

#if CONFIG_IDF_TARGET_ESP32C6
// --- ESP32-C6: alleen om de firmware te testen, niet de definitieve hardware ---
// Vermeden: 4, 5, 8, 9, 15 (opstartgedrag), 12, 13 (USB), 16, 17 (UART0).
static const uint8_t PIN_RELAY[] = {18, 19, 20, 21};

static const uint8_t PIN_ONEWIRE_A = 2;
static const uint8_t PIN_ONEWIRE_B = 3;
static const uint8_t PIN_DHT = 7;

static const uint8_t PIN_IN_THERMOSTAT = 0;
static const uint8_t PIN_IN_AUTO_SWITCH = 1;
static const uint8_t PIN_IN_BURNER_FAULT = 6;

static const uint8_t PIN_TANK_RX = 22;
static const uint8_t PIN_TANK_TX = 23;
#define TANK_SERIAL Serial1   // de C6 heeft geen Serial2

#else
// --- ESP32-WROOM-32: de definitieve hardware ---

// Relaisbord TS0012 (actief-laag). Kanaal 1..4 van het bord.
static const uint8_t PIN_RELAY[] = {25, 26, 27, 13};

static const uint8_t PIN_ONEWIRE_A = 32;  // ketel, buffervat, aanvoer, retour
static const uint8_t PIN_ONEWIRE_B = 33;  // buitensensor
static const uint8_t PIN_DHT = 4;         // DHT11 stookruimte

static const uint8_t PIN_IN_THERMOSTAT = 34;   // kamerthermostaat via 230 V-optocoupler
static const uint8_t PIN_IN_AUTO_SWITCH = 35;  // schakelaar Auto/Manueel (laag = Auto)
static const uint8_t PIN_IN_BURNER_FAULT = 36; // branderstoring via optocoupler

static const uint8_t PIN_TANK_RX = 16;    // TX van de A02YYUW
static const uint8_t PIN_TANK_TX = 17;    // niet gebruikt bij UART automatic
#define TANK_SERIAL Serial2
#endif
