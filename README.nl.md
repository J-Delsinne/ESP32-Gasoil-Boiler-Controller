# ESP32-sturing voor een mazoutketel

[![CI](https://github.com/J-Delsinne/ESP32-Gasoil-Boiler-Controller/actions/workflows/ci.yml/badge.svg)](https://github.com/J-Delsinne/ESP32-Gasoil-Boiler-Controller/actions/workflows/ci.yml)
[![Licentie: MIT](https://img.shields.io/badge/licentie-MIT-blue.svg)](LICENSE)

Een sturing met een ESP32 die de elektromechanische thermostaten van een mazoutketel vervangt. Ze regelt de keteltemperatuur volgens een stooklijn, verwarmt het sanitair warm water onafhankelijk van de kamerthermostaat, meet de mazouttank, heeft een eigen webinterface en meldt alles aan Home Assistant via MQTT.

In deze repo zit alles om er zelf een te bouwen: de firmware, een volledig installatiedossier met schema's, en een kast om te 3D-printen.

**English:** see [README.md](README.md).

![De webinterface: overzicht](docs/images/ui-overzicht.png)

> [!WARNING]
> Dit project schakelt 230 V en bedient een stooktoestel. Werk er alleen aan als je daarvoor bekwaam bent, altijd spanningsloos, en volgens het AREI. Het ontwerp laat de mechanische beveiligingen in de draad naar de brander en software kan ze nooit overbruggen, maar je bouwt en gebruikt het op eigen risico. Aan de brander zelf (sproeier, ontsteking, vlambewaking) verandert dit project niets; dat blijft werk voor de onderhoudstechnicus.

## Waarom

De oorspronkelijke installatie is een klassieke: een aan/uit-ketel op mazout, een CV-kring met eigen pomp en een manuele mengkraan, een buffervat van 150 L dat via een spiraal en een eigen pomp verwarmd wordt, twee mechanische waterthermostaten en één kamerthermostaat op 230 V. Het grote gebrek: het buffervat kon alleen opwarmen terwijl de kamerthermostaat warmte vroeg. Er was ook geen weersafhankelijke regeling, geen inzicht in wat de ketel deed en geen koppeling met domotica.

## Wat ze doet

**Verwarming**

- Weersafhankelijke keteltemperatuur met drie soorten stooklijn: een handmatige lijn tussen twee punten, een lineaire formule en een niet-lineaire formule met een radiatorexponent. De interface tekent de lijn mee.
- Uitschakelgrens voor de buitentemperatuur (zomerstand) met hysteresis; warm water blijft werken.
- Minimale keteltemperatuur (standaard 60 °C) tegen condensatie, en een maximum in de software.
- Hysteresis op de brander, met een minimale aan- en uittijd tegen pendelen.
- De CV-pomp komt pas vrij boven een minimale keteltemperatuur en draait na om de restwarmte te gebruiken.
- De mengkraan blijft manueel: de stooklijn regelt de keteltemperatuur, geen kraan.

**Sanitair warm water**

- Laadt het buffervat zodra het onder zijn temperatuur zakt, onafhankelijk van de kamerthermostaat.
- Voorrang op de verwarming (naar keuze), een maximale laadtijd, een weekschema en een wekelijkse legionellacyclus.
- De boilerpomp draait alleen zolang de ketel warmer is dan het vat.

**CV-vraag**, te kiezen in de interface

- Home Assistant via MQTT (verwarmen kamer per kamer), met een wachttijd waarna een reservebron overneemt.
- De bestaande kamerthermostaat op 230 V, ingelezen via een optocoupler.

**Mazouttank**

- Ultrasone niveausensor (A02YYUW) in een vrije opening van de tank.
- Rechthoekige tank, liggende cilinder, of een peiltabel voor tanks waarvan de inhoud niet evenredig is met de hoogte.
- Verbruik geschat uit de branduren en het sproeierdebiet, per dag, maand en jaar, in liter en in euro.

**Bediening**

- Ingebouwde webinterface, ook op de gsm. Geen cloud, geen app.
- De interface zegt wat de sturing doet en waarom: waar de warmtevraag vandaan komt, wat ze tegenhoudt, en een aftelklok voor de nadraai en de wachttijden van de brander.
- Home Assistant via automatische MQTT-ontdekking: 39 entiteiten.
- Schaduwmodus: de sturing meet en toont wat ze zou doen, terwijl de oude thermostaten de ketel nog bedienen.
- Simulatiemodus: een nagebootste installatie vervangt de sensoren, zodat je instellingen kunt uitproberen aan 60 keer de echte snelheid.
- Firmware bijwerken via wifi, vanuit de browser.
- Eerste instelling via een open hotspot met een instelpagina die vanzelf opent.
- Fabrieksinstellingen voor een klassieke mazoutketel met radiatoren in een matig geïsoleerde woning; één knop zet de regeling terug, een andere wist de sturing volledig.
- Vorstbeveiliging, antiblokkeerloop voor de pompen, waakhond.

## Stand van het project

| Onderdeel | Stand |
|---|---|
| Regellogica | 75 tests slagen op de pc, waaronder nagebootste stookcycli tegen een thermisch model |
| Firmware op de ESP32-WROOM-32 | Draait op tafel: opstarten, wifi instellen, webinterface, instellingen, bijwerken via wifi, DHT11 |
| Firmware op de ESP32-C6 | Bouwt en draait; alleen als testbord gebruikt |
| Simulatiemodus | Nagekeken op het bord |
| MQTT / Home Assistant | Ingebouwd; nog niet nagekeken tegen een echte broker |
| Kast | Gebouwd en bedraad |
| De echte ketel bedienen | **Nog niet gebeurd.** De sturing heeft de ketel nog niet bediend; de ingebruikname volgt het dossier |

Wat hier staat is dus een voorlopige versie: een goed getest ontwerp dat zich nog moet bewijzen aan een ketel.

## Hoe het in elkaar zit

De sturing levert alleen drie geschakelde fases. Een omschakelaar in de bestaande ketelkast kiest tussen de nieuwe sturing (I), de oude thermostaten (II) en uit (0); er is dus altijd een weg terug. De veiligheidsthermostaten zitten na die schakelaar en beveiligen de ketel in beide standen.

De firmware bestaat uit twee delen: een regelkern in gewone C++ zonder Arduino, waar de tests op draaien, en een dunne hardwarelaag eromheen. Zie [docs/architecture.md](docs/architecture.md) (Engels). Het blokschema staat in de [Engelse README](README.md#how-it-fits-together).

## Hardware

| Onderdeel | Hier gebruikt |
|---|---|
| Controller | ESP32-WROOM-32 ontwikkelbord (38 pinnen) op een schroefklemmenbord |
| Uitgangen | Relaisbord 8 kanalen, 5 V, schakelt bij laag signaal, contacten 10 A. Drie kanalen in gebruik, de rest is reserve |
| Ingangen | Optocouplermodule 3 kanalen voor 230 V: kamerthermostaat, schakelaar auto/manueel, branderstoring |
| Temperatuur | 5 × DS18B20 (ketel, buffervat, aanvoer, retour, buiten) op twee 1-Wire-bussen |
| Tankniveau | Ultrasone sensor A02YYUW, uitvoering "UART automatic" |
| Stookruimte | DHT11, temperatuur en vocht |
| Voeding | DIN-railvoeding 230 V naar 5 V |
| Beveiliging | IMIT LS1 met handmatige reset en IMIT BRC aanlegthermostaat, in serie met de brander |
| Kast | 3D-geprint, 329 × 293 × 102 mm, met een metalen DIN-rail en een montageplaat met gaatjes |

De volledige onderdelenlijst, de schema's, de klemmenlijst, de volgorde van werken en de controlelijst staan in het **installatiedossier**:

**➡ [Installatiedossier](https://j-delsinne.github.io/ESP32-Gasoil-Boiler-Controller/)**

Het etiket voor de binnenkant van het deksel toont het aansluitschema en de klemmenlijst:

![Aansluitschema en klemmenlijst](hardware/deksel-etiket.svg)

| Indeling van de kast | Tanksensor op de hals van de tank |
|---|---|
| ![Kast met DIN-rail en montageplaat](hardware/behuizingen/beelden/opbouw.png) | ![Doorsnede van de schroefkap met de tanksensor](hardware/behuizingen/beelden/tank_opbouw.png) |

Alle printbare onderdelen worden door een Python-script gemaakt uit één bestand met maten, [`hardware/behuizingen/maten.json`](hardware/behuizingen/maten.json). De STL-bestanden staan in [`hardware/behuizingen/stl`](hardware/behuizingen/stl), al in de juiste printstand en zonder ondersteuning te printen.

## Webinterface

| Stooklijn | Mazouttank |
|---|---|
| ![Pagina Verwarming met de stooklijn](docs/images/ui-verwarming.png) | ![Pagina Tank met de peiltabel](docs/images/ui-tank.png) |

| Systeem | Gsm |
|---|---|
| ![Pagina Systeem](docs/images/ui-systeem.png) | <img src="docs/images/ui-mobiel.png" alt="Overzicht op een gsm" width="300"> |

De interface is één HTML-bestand, [`web/index.html`](web/index.html), dat bij het bouwen in de firmware verpakt wordt. Ze volgt het lichte of donkere thema van je toestel. Je kunt ze zonder hardware bekijken:

```sh
node web/mock.mjs
# open http://localhost:8099
```

## Aan de slag

### 1. Het gereedschap klaarzetten

Je hebt Python 3.10 of nieuwer nodig. Al de rest komt in een lokale map `.venv`.

```powershell
git clone https://github.com/J-Delsinne/ESP32-Gasoil-Boiler-Controller.git
cd ESP32-Gasoil-Boiler-Controller
.\setup.ps1
```

Op Linux of macOS: zie de [Engelse README](README.md#getting-started).

### 2. De tests draaien

Zonder hardware.

```powershell
.\test.ps1
```

### 3. De firmware op het bord zetten

Sluit de ESP32 aan via USB.

```powershell
.\flash.ps1
```

Latere updates kun je vanuit de browser opladen, op de pagina Systeem. Kant-en-klare firmwarebestanden daarvoor hangen bij de [releases](https://github.com/J-Delsinne/ESP32-Gasoil-Boiler-Controller/releases).

### 4. Eerste start

1. Zolang er geen wifi is ingesteld, zendt de sturing het open netwerk **Mazoutketel-setup** uit. Verbind ermee; de instelpagina opent vanzelf, anders ga je naar `http://192.168.4.1/setup`.
2. Kies je netwerk en vul het wachtwoord in. De sturing herstart en is daarna bereikbaar op `http://mazoutketel.local`.
3. De firmware start altijd in **schaduwmodus**: ze meet en logt, maar stuurt de relais niet. Wijs de temperatuursensoren toe, kijk de metingen na, en zet pas daarna de schaduwmodus uit.
4. Stel op de pagina Systeem een wachtwoord in voor de interface en een voor de nood-hotspot, voor je de sturing aan de ketel hangt.

Valt de wifi later langer dan een minuut weg, dan komt de hotspot terug als noodingang, dan met een wachtwoord. Stel je eigen wachtwoord in op de pagina Systeem; zolang je dat niet doet, geldt de standaardwaarde `mazoutketel`, en die is publiek. De regeling zelf draait altijd door.

De test op tafel, de commando's van de seriële console en de volledige pintabel staan in [docs/hardware.md](docs/hardware.md).

## Home Assistant

Zet MQTT aan op de pagina Systeem en vul je broker in. De sturing meldt zich vanzelf aan en verschijnt als één toestel met temperaturen, de toestand van de brander en de pompen, het tankniveau, het verbruik en de kost, en met bediening voor de stand, het warm water, de stooklijn en een schakelaar **CV-vraag** die je eigen automatiseringen kunnen bedienen om kamer per kamer te verwarmen.

De regeling draait altijd lokaal. Valt de broker of Home Assistant weg, dan blijft de laatste vraag nog een instelbare tijd gelden en neemt daarna de reservebron over. Warm water en de beveiligingen hangen nooit van Home Assistant af.

Entiteiten, onderwerpen en een voorbeeld van een automatisering: [docs/home-assistant.md](docs/home-assistant.md).

## Documentatie

| Document | Taal | Inhoud |
|---|---|---|
| [Installatiedossier](https://j-delsinne.github.io/ESP32-Gasoil-Boiler-Controller/) | Nederlands | Schema's, onderdelen, klemmen en kabels, kast, printen, volgorde van werken, controlelijst, ingebruikname |
| [hardware/LEESMIJ.md](hardware/LEESMIJ.md) | Nederlands | Wegwijzer voor de hardwaremap en de printbare onderdelen |
| [docs/hardware.md](docs/hardware.md) | Nederlands | Test op tafel, seriële console, pintabel, onderdelen, beveiliging |
| [docs/home-assistant.md](docs/home-assistant.md) | Nederlands | MQTT instellen, entiteiten, voorbeeld, onderwerpen |
| [docs/architecture.md](docs/architecture.md) | Engels | Opbouw van de firmware, toestandsmachine, veiligheid, tests |
| [docs/api.md](docs/api.md) | Engels | De REST-API van de sturing en de seriële console |
| [CHANGELOG.md](CHANGELOG.md) | Engels | Wat er per versie veranderd is |

## Veiligheid in het ontwerp

- **De mechanische beveiliging blijft de baas.** Een begrenzer met handmatige reset (LS1) en een aanlegthermostaat (BRC) staan in serie met de brander, na de omschakelaar. Ze werken in beide standen en hangen niet van software af.
- **Uitgangen vallen veilig af.** De relais gebruiken hun maakcontact. Herstart, crasht of valt de ESP32 uit, dan vallen alle relais af: ketel uit.
- **Een weg terug.** De omschakelaar zet de installatie terug op haar oorspronkelijke thermostaten, ook als de sturing weg is.
- **Lokale regeling.** Niets hangt af van wifi, MQTT of Home Assistant.
- **Een sensorfout stopt de brander.** Zonder geldige keteltemperatuur blijft de brander geblokkeerd en verschijnt er een storing.
- **Een sensor wordt niet blind geloofd.** Een meting telt alleen als ze bij de vorige past; een sensor waarvan de waarde springt, wordt onbetrouwbaar verklaard, en voor de ketelsensor betekent dat brander uit. Ook een ketelsensor die veel kouder meet dan de aanvoersensor blokkeert de brander. Brandt de brander vier minuten zonder pomp en wordt de ketel niet warmer, dan blijft de brander vergrendeld tot iemand heeft nagekeken en de storing wist. De aanvoersensor is een tweede begrenzing van de keteltemperatuur.
- **Grenzen in de software komen erbovenop**, niet in de plaats: maximale keteltemperatuur, oververhitting waarbij beide pompen draaien, maximale laadtijd voor het buffervat.
- **Schaduwmodus als standaard** op een nieuwe installatie.

## Bijdragen

Meldingen en pull requests zijn welkom. Lees eerst [CONTRIBUTING.md](CONTRIBUTING.md) (Engels). Kort: hou de regelkern vrij van Arduino-code, schrijf een test bij elke wijziging in gedrag, en zorg dat de tests slagen.

## Licentie

[MIT](LICENSE). De gebruikte bibliotheken en de bron van de stooklijnformules staan in de [Engelse README](README.md#license).
