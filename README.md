# Vitoligno 150-S über Optolink und MQTT auslesen

Ein ESP32 am optischen Serviceanschluss liest den **Viessmann Vitoligno 150-S mit 17 kW** aus. Alle 60 Sekunden veröffentlicht er 13 Werte über WLAN am eigenen MQTT-Broker. Im Heizungskeller braucht der Adapter nur USB-Strom und ein 2,4-GHz-WLAN. Die Firmware läuft direkt mit ESP-IDF und verwendet ausschließlich Lesebefehle.

Unterstützt wird die **Ecotronic 100 mit Gerätekennung `0x2035`**. Der Adapter prüft diese Kennung vor den gerätespezifischen Abfragen. Version **1.0** enthält das ausgewählte Profil für diesen Kessel. Andere Viessmann-Regelungen brauchen ein eigenes, geprüftes Registerprofil.

## Hardware

Der hier verwendete ESP32-Optolink-Lesekopf wurde nach der Bauanleitung von **Der Smarthomer** gebaut. [Bauanleitung auf YouTube](https://www.youtube.com/watch?v=ZnpfA58dQ0o)

| Bauteil | Verwendung im Referenzaufbau |
| --- | --- |
| ESP32 D1 Mini mit USB-C | Klassischer ESP32 mit 4 MB Flash. Der Build verwendet das PlatformIO-Board `esp32dev`. |
| SFH309FA | Dunkler IR-Fototransistor, Empfangsstufe an **GPIO16 (RX)**. |
| SFH4350 | Helle IR-Sendediode, Sendestufe an **GPIO17 (TX)**. |
| Widerstände und Halter für den Lesekopf | Beschaltung, Polarität, Widerstandswerte und mechanische Anordnung gemäß der verwendeten Bauanleitung. |
| USB-Datenkabel und USB-Stromversorgung | Das Datenkabel dient zum Flashen. Am Kessel reicht die Stromversorgung. |

Die Anschlussbezeichnungen beziehen sich auf die GPIO-Nummern des ESP32. Bei D1-Mini-Varianten kann die Lage von GND und 3V3 abweichen. Vor dem Einsetzen den Masseanschluss der optischen Schaltung bei abgezogenem USB-Kabel auf Durchgang zu einem GND-Pin prüfen. Zwischen 3V3 und GND müssen bei USB-Versorgung etwa 3,3 V anliegen. Die optische UART läuft mit **4800 Baud, 8 Datenbits, gerader Parität und 2 Stoppbits**. [Kompaktaufbau mit Pinbelegung](https://community.simon42.com/t/suche-fertig-geloeteten-optolink-esp32-lesekopf/94093/12)

## In Betrieb nehmen

1. **Firmware bauen.** Das Repository enthält den Quellcode. Mit Python 3.12 und `python tools/build.py` entstehen ein vollständiges Installationsabbild und ein kleineres Updateabbild.
2. **Netz einrichten.** Das Konfigurationsprogramm fragt nach WLAN und Broker und erzeugt eine eigene Datei `netz.bin`. Unter macOS gibt es dafür auch `WLAN-einrichten.command`.
3. **Per USB flashen.** Bei der Erstinstallation das kombinierte Abbild an `0x0` und die private Netzkonfiguration an `0x190000` schreiben.
4. **MQTT beobachten.** Im MQTT-Client am eigenen Broker `vitoligno150s/#` abonnieren. Am Schreibtisch zeigt `state` bereits die WLAN-Verbindung und den Suchlauf. Nach dem Aufsetzen am Kessel kennzeichnen `controller_id="0x2035"` und `status="measured"` eine gelungene Messung.

Die ausführbare Befehlsfolge für macOS und Linux umfasst auch Datensicherung, Prüfung und spätere USB-Updates. [Installationsanleitung](docs/installation.md)

## Weboberfläche

Die Firmware 1.0 bietet eine lokale Weboberfläche mit allen 13 Messwerten, dem Optolink-Status und einer aufklappbaren Verbindungsdiagnose. Der Browser fragt den Status etwa alle fünf Sekunden ab. Neue Messwerte kommen im regulären Messzyklus etwa einmal pro Minute.

**Ein gesetztes Webpasswort aktiviert die Oberfläche.** Das Passwort wird bei der WLAN- und MQTT-Einrichtung vergeben. Bleibt das Feld leer, startet der ESP32 den Webserver nicht. Bei einem bereits geflashten Kopf genügt es, die Netzkonfiguration per USB zu aktualisieren. [Weboberfläche nachträglich aktivieren](docs/installation.md#weboberfläche-nachträglich-aktivieren)

Zum Öffnen im Heimnetz die IP-Adresse aus dem Feld `ip` im MQTT-Topic `vitoligno150s/state` ablesen und im Browser `http://<Adapter-IP>/` aufrufen. Der Benutzername lautet `vitoligno`, das Passwort ist das selbst vergebene Webpasswort. Unter `/state` ist derselbe Status als JSON abrufbar.

## MQTT-Werte

Alle Einzelwerte liegen unmittelbar unter `vitoligno150s/`. Zahlen werden als Text mit Dezimalpunkt und ohne Einheit gesendet. Die Betriebsphase ist deutscher Klartext. Die Beispiele zeigen das Datenformat.

| Topic unter `vitoligno150s/` | Bedeutung | Einheit | Beispiel |
| --- | --- | --- | --- |
| `kesseltemperatur` | Kesselwassertemperatur | °C | `72.1` |
| `abgastemperatur` | Abgastemperatur | °C | `166.5` |
| `restsauerstoff` | Restsauerstoff im Abgas laut Lambdasonde | % O₂ | `7.3` |
| `sekundaerluftklappe` | Vom Regler gemeldete Klappenposition | % | `20` |
| `geblaese_ist` | Istdrehzahl des Abgasgebläses | U/min | `2436` |
| `betriebsphase` | Gesamtstatus der Regelung | Text | `Kessel Lastbetrieb` |
| `relative_leistung` | Relativer Leistungswert der Regelung | % | `99` |
| `volllaststunden` | Betriebsstunden bei Volllast | h | `3075` |
| `puffertemperatur_oben` | Pufferfühler 1 | °C | `68.8` |
| `puffertemperatur_mitte` | Pufferfühler 2 | °C | `65.3` |
| `puffertemperatur_unten` | Pufferfühler 3 | °C | `39.8` |
| `puffertemperatur_mittel` | Vom Regler berechnete mittlere Puffertemperatur | °C | `58.0` |
| `pufferladezustand` | Vom Regler berechneter Ladezustand | % | `47` |

Der Leistungswert folgt am getesteten Kessel eng der Gebläsedrehzahl. Für eine Wärmemenge in kWh ist eine eigene Messung erforderlich. Die Bezeichnungen oben, Mitte und unten beziehen sich auf die geprüfte Anlage mit drei angeschlossenen Fühlern.

**`availability`** enthält `online` bzw. den vom Broker bei Verbindungsverlust gesetzten Last Will `offline` (QoS 1, retained). **`state`** liefert Diagnose-JSON bei Zustandsänderungen und etwa alle 15 Sekunden. Einzelwerte werden nach erfolgreicher Basismessung mit QoS 0 ohne Retain gesendet. Wer nach einer Messung abonniert, erhält die Einzelwerte im nächsten Zyklus. Der feste Topic-Präfix ist für einen aktiven Adapter pro Broker vorgesehen. [Register, Statusfelder und Fehlersuche](docs/protokoll.md)

## Prüfstand

Ein Vitoligno 150-S mit 17 kW antwortete über P300 mit `0x2035`, Hardwareindex 0 und Softwareindex 24. Bei der Auswahl der Register wurden in einem rund 100-minütigen Lauf alle 732 Einträge des Ecotronic-Standardkatalogs mit der Vorgängerversion 0.2.0 erfasst. Der Regler meldete Lastbetrieb, die Volllaststunden zählten weiter und die drei Speicherfühler zeigten den Ladeverlauf. Die Zuordnung gilt für die getestete Anlage.

Die Vorgängerversion 0.3.0 wurde auf einem ESP32 per USB geflasht und über WLAN am MQTT-Broker gestartet. Die Ausgabe aller 13 Einzelwerte und der Fall einer fehlenden Betriebsphase wurden simuliert. Der KW-Pfad wurde mit Testtelegrammen geprüft. Ein vollständiger Messzyklus aller 13 Einzelwerte mit Version 1.0 am realen Kessel steht noch aus.

## Entwicklung

`src/opto.c` implementiert die Leseprotokolle P300 und KW. `src/profile.c` enthält die Register, Skalierungen und Phasentexte. `src/network.c` und `src/status.html` stellen MQTT und die optionale lokale Browseransicht bereit.

```sh
cc -std=c11 -Wall -Wextra -Werror -pedantic -Isrc \
  src/opto.c src/profile.c tests/test_opto.c -o /tmp/test-vitoligno
/tmp/test-vitoligno
python -m unittest discover -s tests -p 'test_*.py'
```

Die Python-Tests verwenden die Werkzeuge aus `requirements.txt`. Der mitgelieferte GitHub-Actions-Workflow führt beide Testsuiten aus, baut die beiden Abbilder und verifiziert ihre Prüfsummen. [Workflow](.github/workflows/check.yml) · [Quellen und Lizenzhinweise](NOTICE.md)

## Lizenz

Der Quellcode steht unter der GNU General Public License Version 3 (`GPL-3.0-only`). Die Quellenhinweise nennen die Herkunft der Ecotronic-Register und Betriebsphasen. [Lizenztext](LICENSE) · [Quellenhinweise](NOTICE.md)
