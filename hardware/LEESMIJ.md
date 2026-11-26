# Hardware: bouwen en aansluiten

Alles om de sturing fysiek te bouwen. Begin bij het installatiedossier.

| Wat | Waar |
|---|---|
| **Installatiedossier**: schema's, onderdelenlijst, klemmenlijst, kabels, volgorde van werken, controlelijst | [Online bekijken](https://j-delsinne.github.io/ESP32-Gasoil-Boiler-Controller/), of open [installatiedossier.html](installatiedossier.html) op je eigen pc (dubbelklik) |
| **Etiket voor het deksel**: aansluitschema en klemmenlijst van de gebouwde kast | [deksel-etiket.html](deksel-etiket.html) (print op A4 liggend, schaal 100 %). Aanpassen: [maak_etiket.py](maak_etiket.py) |
| **Printbestanden** (STL, al in de juiste printstand) | [behuizingen/stl](behuizingen/stl) |
| Aanzichten van elk onderdeel | [behuizingen/beelden](behuizingen/beelden) |
| Alle maten op één plaats | [behuizingen/maten.json](behuizingen/maten.json) |
| Het script dat de modellen opbouwt | [behuizingen/maak_modellen.py](behuizingen/maak_modellen.py) |
| Eerste test op tafel, pinnen, webinterface | [../docs/hardware.md](../docs/hardware.md) |
| Koppeling met Home Assistant | [../docs/home-assistant.md](../docs/home-assistant.md) |

## In het kort

1. Print eerst het proefstuk voor de tank: `tank_draadtest.stl`, en draai de ring op de hals van de vrije tankopening (hoofdstuk 08 van het dossier).
2. Klopt een maat niet, pas ze dan aan in `behuizingen/maten.json` en voer in de projectmap `.\maak-modellen.ps1` uit. Alle STL-bestanden en beelden worden dan opnieuw gemaakt (duurt een paar minuten).
3. Print de rest en volg hoofdstuk 09 van het dossier.

## Wat je print

| Bestand | Onderdeel | Materiaal |
|---|---|---|
| `kast_bak.stl`, `kast_deksel.stl` | De kast (329 × 293 × 102 mm) | PETG of ASA, liefst vlamvertragend |
| `montageplaat.stl` | Vlakke plaat met gaatjes; draagt het relaisbord, de optocouplers en de ESP32 | PETG of ASA |
| `afstandsbus.stl`, `afstandsbussen_16x.stl` | Losse, verstelbare afstandsbussen voor de borden (12 nodig) | PETG of ASA |
| `tanksensor_basis_100x8.stl` | Schroefkap met binnendraad 100 × 8 mm, draait over de hals van de vrije tankopening | PETG |
| `tanksensor_basis_vlak.stl` | Alternatief: schijf voor op de bestaande dop van de tank | PETG |
| `tanksensor_kap.stl` | Ronde kap over de tanksensor | PETG |
| `tank_draadtest.stl` | Proefring met dezelfde binnendraad als de schroefkap | PETG |
| `buitenvoeler.stl` | Houder voor de buitenvoeler | ASA, licht van kleur |
| `leidingklem_15` … `_35.stl` | Klem voor een sensor op een leiding | ASA of ABS |
| `dht11_bakje.stl`, `dht11_deksel.stl` | Bakje voor de DHT11 | PETG |

## Niet geprint, wel nodig

De metalen DIN-rail, de automaat, de voeding, de omschakelaar, de rijgklemmen, de wartels en de twee thermostaten (IMIT LS1 en BRC) koop je. De volledige lijst staat in hoofdstuk 02 van het dossier.
