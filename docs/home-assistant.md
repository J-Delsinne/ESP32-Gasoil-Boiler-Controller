# Home Assistant

De sturing praat met Home Assistant via MQTT en meldt zichzelf aan (automatische ontdekking). Nodig: de Mosquitto-broker en de MQTT-integratie in Home Assistant.

## Instellen

1. Open de webinterface van de ketel, ga naar **Systeem → Home Assistant (MQTT)**.
2. Vul het adres van de broker in (meestal het IP-adres van Home Assistant), poort 1883, en de gebruikersnaam en het wachtwoord van een MQTT-gebruiker.
3. Vink **Koppeling ingeschakeld** aan en sla op.
4. In Home Assistant verschijnt onder **Instellingen → Apparaten → MQTT** het toestel **Mazoutketel**.

## Entiteiten

| Soort | Entiteiten |
|---|---|
| Metingen | Ketel, Buffervat, Aanvoer, Retour, Buiten, Stookruimte, Stookruimte vocht, Keteldoel, Tankinhoud, Tankniveau, Branderuren, Branderstarts, Geschat verbruik, Verbruik vandaag, Verbruik deze maand, Geschatte kost, Kost vandaag, Kost deze maand, Waarde tankinhoud, Toestand, Storingen, Wifi-signaal |
| Status | Brander, CV-pomp, Boilerpomp, Storing, Tank bijna leeg, Zomerstand |
| Uitleg | Uitleg (wat de sturing nu doet, bv. "Nadraai: pomp draait nog 4 min"), Verwarming (waar de CV-vraag vandaan komt, bv. "Vraag van Home Assistant" of "Uit: zomerstand"), Warm water status (bv. "Laden tot 55 °C") |
| Bedienen | Stand, Warm water, Warm water temperatuur, Stooklijn vorm, Stooklijn verschuiving, Uitschakelgrens buitentemperatuur, Prijs per liter |
| CV-vraag | Schakelaar **CV-vraag** |

Schaduwmodus, relaiskanalen en veiligheidsgrenzen zijn bewust niet via Home Assistant te wijzigen.

## Verwarmen kamer per kamer

1. Kies in de webinterface onder **Verwarming → Bron van de CV-vraag**: *Home Assistant*, met als reservebron de kamerthermostaat. Zolang dat niet gebeurd is, doet de schakelaar **CV-vraag** niets; de entiteit **Verwarming** toont dan welke bron wel gebruikt wordt.
2. Maak in Home Assistant een automatisering die de schakelaar **CV-vraag** aanzet zodra minstens één kamer warmte vraagt.

Voorbeeld (pas de namen van je eigen thermostaten aan):

```yaml
alias: Mazoutketel CV-vraag
mode: restart
trigger:
  - platform: state
    entity_id:
      - climate.woonkamer
      - climate.keuken
      - climate.badkamer
    attribute: hvac_action
  - platform: homeassistant
    event: start
action:
  - if:
      - condition: or
        conditions:
          - condition: state
            entity_id: climate.woonkamer
            attribute: hvac_action
            state: heating
          - condition: state
            entity_id: climate.keuken
            attribute: hvac_action
            state: heating
          - condition: state
            entity_id: climate.badkamer
            attribute: hvac_action
            state: heating
    then:
      - service: switch.turn_on
        target:
          entity_id: switch.mazoutketel_cv_vraag
    else:
      - service: switch.turn_off
        target:
          entity_id: switch.mazoutketel_cv_vraag
```

De sturing doet de rest: stooklijn, pompen, voorrang voor warm water en alle beveiligingen.

## Als Home Assistant wegvalt

- Is de broker onbereikbaar of meldt Home Assistant zich af, dan blijft de laatste CV-vraag nog gelden gedurende de wachttijd (standaard 10 minuten). Daarna neemt de reservebron over en toont de interface een melding.
- Komt Home Assistant terug, dan neemt het de CV-vraag vanzelf weer over.
- Warm water en de beveiligingen hangen nooit van Home Assistant af.

Eén bekende beperking: herstart de ESP32 terwijl de broker wel draait maar Home Assistant zelf niet, dan gebruikt de sturing de laatste CV-vraag die de broker bewaard heeft, tot Home Assistant terug online is. De trigger "bij opstarten" in de automatisering hierboven zet de vraag dan weer juist.

## Onderwerpen (voor wie wil meekijken)

`<id>` is `mazoutketel_` gevolgd door de laatste zes tekens van het MAC-adres.

| Onderwerp | Inhoud |
|---|---|
| `<id>/status` | `online` of `offline` |
| `<id>/state` | alle waarden als JSON, om de 10 seconden en bij elke verandering |
| `<id>/set/cv_vraag` | `ON` / `OFF` |
| `<id>/set/stand` | `Uit`, `Alleen warm water`, `Automatisch` |
| `<id>/set/warm_water` | `ON` / `OFF` |
| `<id>/set/warm_water_temperatuur` | 40 tot 65 |
| `<id>/set/stooklijn_verschuiving` | -15 tot 15 |
| `<id>/set/stooklijn_vorm` | `Handmatig`, `Lineair`, `Niet-lineair` |
| `<id>/set/uitschakelgrens` | 10 tot 30 |
| `<id>/set/prijs_per_liter` | 0 tot 3 |
