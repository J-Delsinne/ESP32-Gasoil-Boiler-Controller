# Hardware

> Het volledige bouwdossier, met de aansluitschema's, de klemmenlijst, de onderdelenlijst en de printbestanden, staat in [hardware/installatiedossier.html](../hardware/installatiedossier.html). Dit document blijft de plek voor de eerste test op tafel, de pinnen en de webinterface. Waar de twee verschillen, geldt het dossier.

## Aanwezig

| Onderdeel | Rol | Opmerking |
|---|---|---|
| ESP32-WROOM-32 (devboard) | Controller | Alleen wifi, geen Ethernet. Voldoende GPIO voor alles hieronder. |
| SunFounder TS0012, 8-kanaals 5 V relaisbord | Brander, CV-pomp, boilerpomp + 5 reserve | Actief-laag, optocouplers, 10 A / 250 VAC contacten. |
| DHT11 | Temperatuur en vocht in de stookruimte | Te onnauwkeurig (±2 °C) voor kamerregeling of watertemperaturen. |

### Relaisbord aansluiten op de ESP32

- Jumper tussen `VCC` en `JD-VCC` verwijderen.
- `JD-VCC` → 5 V van de voeding (spoelen), `VCC` → 3,3 V van de ESP32 (ingangen), `GND` gemeenschappelijk.
- Een ingang laag = relais aan. Een zwevende ingang (ESP in reset of stroomloos) = relais uit.
- Belasting op de **NO**-contacten, zodat alles uitvalt als de sturing wegvalt.
- Nog te testen op tafel: schakelt elk relais betrouwbaar met 3,3 V op `VCC`, en blijft alles uit tijdens opstarten en flashen.

## Eerste test op tafel

Flashen en console openen: `.\flash.ps1` in de projectmap. De firmware start altijd in **schaduwmodus**: ze meet en logt, maar stuurt geen relais.

1. `test 1` tot `test 4`: elk relais klikt 2 s. Controleer ook dat er niets klikt tijdens opstarten en flashen.
2. `scan`: lijst de DS18B20-sensoren op bus A. Warm er één op met je hand om te zien welke welke is.
3. `assign ketel 0`, `assign vat 1`, `assign aanvoer 2`, `assign retour 3`: rol per sensor vastleggen (blijft bewaard).
4. `dht`: controleert de DHT11 van de stookruimte. Toont of de datalijn verbonden is en of de sensor antwoordt.
5. `status`: alle metingen, de tankafstand en wat de regeling zou doen.
5. `set thermostaat 1` (en eventueel `set schakelaar 1`, `set storing 1`) zodra die ingang bedraad is. Een niet-aangesloten ingang moet op 0 blijven.
6. `set schaduw 0`: de relais worden echt gestuurd. Pas doen als alles hierboven klopt.

### Webinterface

- **Eerste setup:** zolang er geen werkende wifi is ingesteld, zendt de ESP het open netwerk `Mazoutketel-setup` uit (zonder wachtwoord). Verbind ermee; de instelpagina opent vanzelf (captive portal). Gebeurt dat niet, open dan `http://192.168.4.1/setup`. Kies je netwerk, vul het wachtwoord in en de sturing herstart.
- Lukt de verbinding, dan verdwijnt de hotspot en is de interface bereikbaar op `http://mazoutketel.local` of het IP-adres dat `status` toont. Lukt ze niet (fout wachtwoord), dan komt de open hotspot terug.
- Wifi instellen kan ook in de console met `wifi <naam> <wachtwoord>`.
- **Daarna:** valt de wifi langer dan een minuut weg, dan komt de hotspot terug als noodingang, maar met een wachtwoord. Dat stel je in op de pagina Systeem of met `set hotspot <wachtwoord>` in de console; zolang je niets instelt, geldt de standaardwaarde `mazoutketel`. De regeling zelf draait altijd door.
- Alles uit de console (sensoren toewijzen, relais testen, schaduwmodus) kan ook in de interface onder Systeem.
- De interface bekijken zonder ESP32: `node web/mock.mjs` en open `http://localhost:8099`.

### Fabrieksinstellingen

Onder **Systeem → Fabrieksinstellingen** staan twee knoppen. In de console heten ze `fabrieksreset regeling` en `fabrieksreset alles`.

- **Regeling terugzetten:** stooklijn, brander, warm water, zomergrens, nadraai en de tijdschema's gaan terug naar de fabriekswaarden. De tank, de bron van de CV-vraag, de relais en ingangen, de wachtwoorden, wifi en Home Assistant blijven staan.
- **Alles wissen:** het hele geheugen wordt gewist, ook wifi, wachtwoorden, de toewijzing van de sensoren en de branderuren. De sturing herstart als een nieuw toestel: in schaduwmodus en met het open netwerk `Mazoutketel-setup`.

De fabriekswaarden zijn een vertrekpunt voor een klassieke mazoutketel met radiatoren in een matig geïsoleerde woning uit de jaren 80:

| Instelling | Waarde |
|---|---|
| Stooklijn | niet-lineair, helling 1,6, niveau 30, exponent 1,3: ongeveer 75 °C bij -10 °C buiten en 62 °C bij 0 °C |
| Keteltemperatuur | minimaal 60 °C, maximaal 80 °C, softwaregrens 85 °C |
| Brander | schakelverschil 8 °C, minstens 4 minuten aan en 6 minuten rust |
| CV-pomp | vrij vanaf 50 °C ketel, 5 minuten nadraai |
| Zomergrens | 18 °C buiten |
| Warm water | 55 °C (eco 40 °C), schakelverschil 7 °C, ketel 15 °C boven het vat, geen voorrang, hoogstens 45 minuten per lading |
| Legionella | wekelijks, 62 °C |

Stel daarna de stooklijn af op het huis: wordt het bij vrieskou niet warm genoeg, verhoog dan de helling. Boven ongeveer 1 °C buiten vraagt de stooklijn minder dan 60 °C; de ketel blijft dan op dat minimum.

### Simulatie

Onder **Systeem → Simulatie** rekent de sturing met een nagebootste ketel in plaats van met de sensoren. Op het overzicht verschijnt dan een kaart om de buitentemperatuur en de kamerthermostaat te veranderen, de tijd te versnellen (10× of 60×) en warm water te tappen.

- De relais blijven tijdens de simulatie altijd uit, ook als de schaduwmodus uit staat. De echte ketel wordt dus niet gestuurd.
- Branderuren en verbruik uit de simulatie worden getoond maar nooit bewaard; na het stoppen staan de echte tellers er weer.
- Home Assistant krijgt de nagebootste waarden, met "Simulatie:" voor de toestand.
- De instelling blijft bewaard na een herstart. Zet ze uit voor de sturing aan de echte ketel gaat.

Een versleten relais vervangen: `set relais brander 4` zet de brander op kanaal 4.

## Testbord ESP32-C6

Om de firmware te testen zolang de ESP32-WROOM-32 er niet is: `.\flash.ps1 c6`. Dit is geen definitieve hardware.

| Functie | GPIO op de C6 |
|---|---|
| Relais 1-4 | 18, 19, 20, 21 |
| 1-Wire bus A / bus B | 2 / 3 |
| DHT11 | 7 |
| Ingangen thermostaat / schakelaar / storing | 0 / 1 / 6 |
| Tanksensor RX / TX | 22 / 23 |

De C6 gebruikt een andere 1-Wire-bibliotheek (OneWireNg), omdat de gewone niet voor deze chip compileert. Het gedrag van de sensoren op de C6 zegt dus niet alles over de WROOM.

## Pintoewijzing

| Functie | GPIO | Opmerking |
|---|---|---|
| Relais 1: brandervrijgave | 25 | |
| Relais 2: CV-pomp | 26 | |
| Relais 3: boilerpomp | 27 | |
| Relais 4: reserve | 13 | |
| 1-Wire bus A: ketel, buffervat, aanvoer, retour | 32 | 4,7 kΩ pull-up naar 3,3 V |
| 1-Wire bus B: buitensensor | 33 | aparte bus wegens lange kabel, 2,2-4,7 kΩ pull-up |
| DHT11 | 4 | |
| Ingang: kamerthermostaat | 34 | alleen-ingang, via optocoupler |
| Ingang: schakelaar Auto/Manueel | 35 | alleen-ingang, externe pull-up |
| Ingang: branderstoring | 36 | optioneel, via optocoupler |
| Ingang: brander draait | 39 | optioneel, via optocoupler |
| Tanksensor (UART) | 16 (RX), 17 (TX) | |
| Gereserveerd: I2C | 21, 22 | |
| Gereserveerd: SPI voor Ethernet (W5500) | 18, 19, 23, 5 | |

Bewust vermeden voor relais: GPIO 0, 2, 5, 12, 14, 15 (geven een puls of bepalen het opstartgedrag) en 1, 3 (USB-serieel).

## Nog aan te kopen

### Zeker nodig

| Onderdeel | Aantal | Waarvoor |
|---|---|---|
| DS18B20 waterdichte sensor (RVS-huls, 1-3 m kabel) | 5 + 1 reserve | ketel, buffervat, aanvoer, retour, buiten |
| Weerstand 4,7 kΩ | 2 | pull-up per 1-Wire bus |
| DIN-rail voeding 5 V, min. 2 A (bv. Mean Well HDR-15-5) | 1 | ESP32 + 8 relaisspoelen (ca. 0,6 A) |
| Schroefklem-breakout voor het ESP32-devboard | 1 | stevige aansluitingen in plaats van dupont-draadjes |
| Omschakelaar I-0-II, 3- of 4-polig | 1 | Auto / Manueel: brander, CV-pomp en boilerpomp terug naar de oude thermostaten. Komt in de bestaande ketelkast, niet in de nieuwe kast |
| Geprinte kast (zie het dossier) met een metalen DIN-rail van 264 mm | 1 | alles afgesloten, minstens 50 cm van de ketel |
| Automaat 6 A (F1) | 1 | beveiligt de kast en de verbruikers in stand I |
| Rijgklemmen, adereindhulzen, soepele draad 0,75-1,5 mm² | - | bedrading |

### Sterk aanbevolen

Keuze: de brander en pompen worden rechtstreeks door de printrelais geschakeld, zonder tussenrelais met 230 V spoel. Gevolg: het branderrelais kan sneller verslijten door de inductieve last. Er zijn 5 reservekanalen; het relaiskanaal per functie wordt instelbaar, zodat een versleten relais zonder solderen vervangen is.

| Onderdeel | Aantal | Waarvoor |
|---|---|---|
| 230 V AC-detectiemodule met optocoupler (1 of meer kanalen) | 1-3 | kamerthermostaat, branderstoring en "brander draait" veilig inlezen |
| Dompelhulzen of aanlegklemmen + isolatie | naar behoefte | afhankelijk van vrije ruimte in de bestaande thermostaathulzen |

### Tankniveau

De firmware ondersteunt beide; het type is een instelling.

**Optie A: ultrasoon (bovenop de tank)**

| Onderdeel | Opmerking |
|---|---|
| A02YYUW, uitvoering **UART automatic** (gekozen) | meet de afstand tot het oppervlak en stuurt die continu door |

- Aansluiting: 3,3 V, GND, sensor-TX naar GPIO 16 (RX). Op 3,3 V gevoed is er geen spanningsdeler nodig. Specificaties controleren bij levering.
- De sensor is een plat blokje van 85 × 30 mm met twee omvormers en twee bevestigingsogen, geen ronde sonde. De geprinte basis en kap staan in het dossier.
- Aderkleuren volgens de tekening van DFRobot: rood = voeding, zwart = massa, groen = TX (naar GPIO 16), blauw = RX (blijft los).
- Montage in een vrije opening bovenaan, loodrecht boven het oppervlak, zo ver mogelijk van de tankwand, de inkepingen en de vulpijp.
- Blinde zone ca. 3 cm, bereik ca. 4,5 m.

**Optie B: hydrostatische dompelsonde (op de bodem)**

| Onderdeel | Opmerking |
|---|---|
| Dompelsonde 4-20 mA, bereik 0-2 m (of passend bij de tankhoogte) | uitvoering voor diesel/stookolie: FKM/Viton-dichtingen en brandstofbestendige kabel |
| ADS1115 (16 bit, I2C, 4 kanalen) | geen 8 bit (te grof) en geen 24 bit (bedoeld voor weegcellen) |
| Precisieweerstand 150 Ω, 0,1 % | zet 4-20 mA om in 0,6-3,0 V |
| DIN-rail voeding 24 V (klein, bv. Mean Well HDR-15-24) | voeding van de sonde; controleer het spanningsbereik van de sonde |

- Aansluiting: 24 V+ naar sonde+, sonde− naar de ADS1115-ingang A0 en via de 150 Ω-weerstand naar GND. GND van de 24 V-voeding verbinden met GND van de ESP32.
- ADS1115: voeding 3,3 V, SDA op GPIO 21, SCL op GPIO 22.
- De sonde meet druk; de firmware rekent om met de dichtheid van mazout (0,84).
- Draadbreuk of kortsluiting (buiten 3,5-21 mA) wordt als storing gemeld.
- Geschikt voor elke tank, ook diep of ondergronds; geen blinde zone.

### Optioneel

| Onderdeel | Waarvoor |
|---|---|
| W5500 Ethernet-module | bekabeld netwerk in plaats van wifi |
| Extra DS18B20 op lange kabel | eigen kamersensor (de DHT11 is daar niet goed genoeg voor) |

## Bestaande installatie

- **Waterthermostaten:** 2× IMIT TR2 (capillair, mechanisch, wisselcontact). Blijven zitten en sturen in stand Manueel.
- **Kamerthermostaat:** schakelt nu 230 V, kan ook potentiaalvrij.
- **Ketel:** merk en type onbekend. De minimale keteltemperatuur blijft daarom op de veilige fabriekswaarde van 60 °C; met 8 °C schakelverschil zakt de ketel dan niet onder 52 °C.
- **Tank:** kunststof, bovengronds. Tankniveau met A02YYUW.

## Bewaking van de sensoren

De sturing gelooft een sensor niet blind. Vier controles staan tussen een sensor en de brander:

- **Een meting moet bij de vorige passen.** Springt een sensor (tientallen graden tussen twee metingen), dan geldt de vorige waarde nog hoogstens 15 seconden. Blijft hij springen, dan is hij onbetrouwbaar tot hij 5 minuten rustig meet. Voor de ketelsensor betekent dat: brander uit, melding **Ketelsensor onbetrouwbaar**.
- **De ketel kan niet veel kouder zijn dan zijn aanvoer.** Meet de ketelsensor 25 °C of meer onder de aanvoersensor, dan meet hij de ketel niet. De brander gaat meteen uit (melding **Ketelsensor klopt niet**); duurt het een minuut, dan blijft hij vergrendeld.
- **Een brander die brandt, moet de ketel opwarmen.** Brandt de brander 4 minuten zonder pomp en wordt de ketelsensor geen 2 °C warmer, dan zit de sensor niet goed in de ketel of brandt de brander niet. De brander blijft dan vergrendeld (melding **Ketel warmt niet op**).
- **De aanvoersensor begrenst mee.** Haalt de aanvoer de maximale keteltemperatuur, dan stopt de brander, wat de ketelsensor ook zegt.

Een vergrendelde storing blokkeert ook de vorstbeveiliging. Ze blijft tot je hebt nagekeken en op **Storing wissen** drukt; in de console is dat `storing wissen`.

Wat te doen bij **Ketelsensor onbetrouwbaar** of **Ketelsensor klopt niet**:

1. Zet de omschakelaar op Manueel als je warmte nodig hebt; de oude thermostaten nemen over.
2. Kijk de drie draden van die sensor na aan de klemmen `T+`, `GN` en `TK`. Een losse voedings- of massadraad geeft precies dit beeld: de andere sensoren op dezelfde bus meten goed, deze springt.
3. Blijft het, vervang dan de sensor en wijs de nieuwe toe als Ketel onder Systeem.

De interface en Home Assistant tonen altijd de ruwe meting, ook van een sensor die niet vertrouwd wordt. Zo zie je wat de sensor zegt.

Deze bewaking is software. Ze vervangt de veiligheidsthermostaat met handmatige reset niet.

## Beveiliging

- **IMIT BRC (aanlegthermostaat, 20-90 °C):** extra maximaalbegrenzing op de aanvoerleiding, vlak bij de ketel, vast in serie met de brander in zowel Auto als Manueel. Dit is een regelthermostaat met een schakeldifferentie van ca. 8 K die vanzelf weer inschakelt; het is geen veiligheidsbegrenzer met handmatige reset.
- **De ketel heeft geen veiligheidsthermostaat.** Een begrenzer met handmatige reset (bv. IMIT LS1, 90-110 °C, of een aanlegversie als er geen vrije dompelhuls is) is daarom nodig, vast in serie met de brander. Reden: de brander wordt rechtstreeks door een printrelais geschakeld; als dat contact vastbrandt, stopt de brander niet meer en kan software dat niet verhelpen.
- **Kamerthermostaat (Honeywell):** blijft op 230 V en wordt via een 230 V-optocouplermodule ingelezen, zodat stand Manueel werkt zoals vandaag.
- **Tank:** 2000 L, 180 cm hoog. In te stellen in de configuratie; bij de eerste vulbeurt te ijken.

## Nog te bepalen aan de installatie

- Wat elke TR2 meet (ketel of buffervat) en wat er op zijn klemmen C, 1 en 2 is aangesloten.
- Hoe de brander nu geschakeld wordt (230 V via de thermostaatketen?).
- Of er plaats is voor extra sensoren in de bestaande dompelhulzen.
- Tank: of er een vrije opening bovenaan is voor de sensor.
- Sproeierdebiet van de brander (staat op het onderhoudsattest), voor de verbruiksschatting.
