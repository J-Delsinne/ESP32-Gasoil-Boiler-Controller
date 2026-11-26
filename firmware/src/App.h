#pragma once
// Gedeelde toestand van de firmware (gedefinieerd in main.cpp).
#include <Arduino.h>

#include "AppConfig.h"
#include "Controller.h"
#include "History.h"
#include "Net.h"
#include "Sim.h"
#include "Usage.h"
#include "hal/Relays.h"
#include "hal/TankSensor.h"
#include "hal/TempSensors.h"

extern AppConfig cfg;
extern Relays relays;
extern TempSensors temps;
extern TankUltrasonic tank;
extern Net net;
extern History history;
extern Usage usage;
extern Live live;
extern Sim sim;
extern control::Controller controller;
extern control::Outputs lastOut;
extern float roomTemp;
extern float roomHumidity;
extern bool inputNow[3];      // wat de ingangen nu meten: thermostaat, schakelaar, storing

control::Seconds uptimeSeconds();
uint32_t burnerRunTotal();    // seconden, ook over herstarts heen
uint32_t burnerStartsTotal();
void simReset();               // nagebootste ketel terug naar de beginstand
void applyConfigChange();     // bewaren en de uitgangen veilig bijwerken

void webBegin();
void webLoop();

// Koppeling met Home Assistant via MQTT (Mqtt.cpp).
void mqttBegin();
void mqttLoop();
void mqttConfigChanged();   // opnieuw verbinden met de nieuwe instellingen
bool mqttConnected();
bool mqttHaAlive();         // broker bereikbaar en Home Assistant meldt zich online
bool mqttDemandKnown();     // Home Assistant heeft al een CV-vraag doorgegeven
bool mqttDemand();          // laatste CV-vraag van Home Assistant
