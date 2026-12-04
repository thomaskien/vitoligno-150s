# Quellen und Fremdanteile

## Ecotronic-Register und Betriebsphasen

Die Registerauswahl, Skalierungen und deutschen Meldungen für `Ecotronic_Kessel_Gesamtstatus` beruhen auf dem Ecotronic-100-Katalog des Projekts **vitohome** von SoulSolistice und den dort genannten Mitwirkenden. Verwendet wurde der Commit `0f2475d3d619e2e5244e9eb7a669e0bc3ae2179f`. Für diese Firmware wurden die benötigten Einträge ausgewählt und die Phasencodes in eine native C-Tabelle in `src/profile.c` übertragen. vitohome benennt für das Quellprojekt die GNU General Public License Version 3. [Originalkatalog](https://github.com/SoulSolistice/esphome_vitohome/blob/0f2475d3d619e2e5244e9eb7a669e0bc3ae2179f/example/catalogs/de/ecotronic_100.yaml) · [Credits des Quellprojekts](https://github.com/SoulSolistice/esphome_vitohome/blob/0f2475d3d619e2e5244e9eb7a669e0bc3ae2179f/NOTICE.md) · [Lizenztext](LICENSE)

## Optische Schnittstelle und Hardware

Der UART-Treiber verwendet die von der openv-Community dokumentierten Protokolle P300 und KW. Der verwendete ESP32-Lesekopf folgt der verlinkten Bauanleitung. [openv P300](https://github.com/openv/openv/wiki/Protokoll-300) · [openv KW](https://github.com/openv/openv/wiki/Protokoll-KW) · [Bauvideo](https://youtu.be/ZnpfA58dQ0o) · [Referenzaufbau](https://community.simon42.com/t/suche-fertig-geloeteten-optolink-esp32-lesekopf/94093/12)

## Build-Werkzeuge

PlatformIO installiert Espressifs ESP-IDF und die ESP32-Toolchain beim Build. Die Lizenzen der einzelnen Framework-Komponenten und Werkzeuge finden sich bei den jeweiligen Projekten. Dieses Repository veröffentlicht den Quellcode. [PlatformIO Espressif32 6.12.0](https://github.com/platformio/platform-espressif32/tree/v6.12.0) · [ESP-IDF 5.5](https://github.com/espressif/esp-idf/tree/v5.5) · [esptool 4.9.0](https://github.com/espressif/esptool/tree/v4.9.0)

Dieses unabhängige Projekt nutzt die Namen Viessmann, Vitoligno und Optolink zur Bezeichnung der unterstützten Hardware.
