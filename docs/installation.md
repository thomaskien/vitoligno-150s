# Installation und Updates

Die Befehle gelten für macOS und Linux und werden im Hauptverzeichnis des ausgepackten oder geklonten Projekts ausgeführt. Benötigt werden Python 3.12 mit `venv`, Git, beim ersten Build Internetzugang und ein per USB angeschlossener ESP32 mit 4 MB Flash. Unter macOS können die Xcode Command Line Tools, unter Linux die Compiler- und Build-Werkzeuge der Distribution erforderlich sein. Esptool greift als aktueller Benutzer auf den seriellen Port zu.

## 1. Werkzeuge und Firmware

```sh
python3.12 -m venv .venv
. .venv/bin/activate
python -m pip install -r requirements.txt
python tools/build.py
```

Der Build verwendet PlatformIO 6.1.19 mit Espressif32 6.12.0 und ESP-IDF 5.5.0. Das Hilfsprogramm baut unter `/tmp` und unterstützt damit Leerzeichen im Projektpfad. PlatformIO legt die Werkzeuge standardmäßig unter `~/.cache/vitoligno/pio-core` ab. Im Zielordner `firmware/` entstehen die folgenden Dateien.

| Datei | Zweck |
| --- | --- |
| `vitoligno150s.bin` | Erstinstallation ab `0x0`, einschließlich Bootloader, Partitionstabelle und Anwendung |
| `vitoligno150s-app.bin` | Anwendung für ein vorhandenes Gerät mit derselben Partitionstabelle, ab `0x10000` |
| `SHA256SUMS` | SHA-256-Prüfsummen für diese beiden lokal gebauten Dateien |

Prüfsummen unter macOS mit `(cd firmware && shasum -a 256 -c SHA256SUMS)` prüfen, unter Linux mit `(cd firmware && sha256sum -c SHA256SUMS)`.

## 2. Private Netzkonfiguration erzeugen

```sh
mkdir -p "$HOME/.config/vitoligno"
python tools/netzkonfig.py --bearbeiten "$HOME/.config/vitoligno/netz.bin"
```

Alternativ unter macOS `WLAN-einrichten.command` im Finder öffnen. Der Starter verwendet seine eigene Python-Umgebung unter `~/.venvs/vitoligno`. Beide Wege schreiben dieselbe Konfigurationsdatei.

- **WLAN** benötigt SSID und Passwort des erreichbaren 2,4-GHz-Netzes.
- **MQTT** benötigt die URI des eigenen Brokers, etwa `mqtt://mqtt.example.org:1883`. Den Beispielhost durch den tatsächlichen Namen oder die IP ersetzen. Benutzername und Passwort werden gesondert abgefragt. Für den Adapter genügt das Recht, auf `vitoligno150s/#` zu veröffentlichen.
- **TLS** wird über `mqtts://` gewählt, beispielsweise mit Port 8883. Einen vom Adapter erreichbaren NTP-Server für die Zertifikatsprüfung angeben. Für einen privaten Aussteller lässt sich dessen CA-Zertifikat als PEM-Datei einlesen.

`netz.bin` ist eine **unverschlüsselte 24-KiB-NVS-Partition** mit den eingegebenen Zugangsdaten. Das Programm schreibt sie mit Dateimodus 0600. Die Datei und vollständige Flash-Sicherungen gehören in einen privaten Ordner. [NVS-Partitionsgenerator von Espressif](https://docs.espressif.com/projects/esp-idf/en/v5.5/esp32/api-reference/storage/nvs_partition_gen.html)

## 3. USB-Port feststellen und Flash sichern

```sh
python -m serial.tools.list_ports -v
```

Den angezeigten Port übernehmen. Typische Namen beginnen unter macOS mit `/dev/cu.usbserial` oder `/dev/cu.usbmodem` und unter Linux mit `/dev/ttyUSB` oder `/dev/ttyACM`.

```sh
printf 'USB-Port des Adapters: '
read -r PORT
python -m esptool --chip esp32 --port "$PORT" flash_id
```

Für den beschriebenen Aufbau muss die Ausgabe einen klassischen ESP32 und **4 MB Flash** bestätigen. Vor der ersten Installation den Flash sichern. Der folgende Befehl erzeugt für jede Sicherung einen neuen Dateinamen.

```sh
umask 077
BACKUP=$(mktemp "$HOME/.config/vitoligno/esp32-backup.XXXXXXXX")
python -m esptool --chip esp32 --port "$PORT" read_flash 0 0x400000 "$BACKUP"
wc -c "$BACKUP"
python -m esptool --chip esp32 --port "$PORT" verify_flash 0 "$BACKUP"
```

Die Sicherung muss 4.194.304 Bytes groß sein. Nach einer erfolgreichen Prüfung kann sie auf **denselben Adapter** mit `python -m esptool --chip esp32 --port "$PORT" write_flash 0 "$BACKUP"` zurückgespielt werden. Dabei wird der gesamte Flash durch den Sicherungsstand ersetzt.

## 4. Erstinstallation

```sh
python -m esptool --chip esp32 --port "$PORT" write_flash \
  0x0 firmware/vitoligno150s.bin \
  0x190000 "$HOME/.config/vitoligno/netz.bin"
```

Der ESP startet anschließend neu. Am Broker `vitoligno150s/#` abonnieren, etwa mit MQTT Explorer oder für einen lokalen Broker ohne Anmeldung mit `mosquitto_sub -h mqtt.example.org -t 'vitoligno150s/#' -v`. Zuerst sollten `availability=online` und Meldungen auf `state` erscheinen.

Den Adapter am Kessel über USB versorgen und den optischen Kopf gemäß dem Bauplan aufsetzen. Nach erfolgreicher Abfrage stehen in `state` die Kennung `0x2035`, das Protokoll und die Werte. Die Kesseltemperatur und die übrigen verfügbaren Messwerte mit der gleichzeitig angezeigten Kesseldiagnose vergleichen.

## USB-Update und geänderte Zugangsdaten

Bei einem bestehenden Adapter mit dem [hier festgelegten Partitionslayout](../partitions.csv) wird nur die Anwendung aktualisiert. Der ESP behält dabei seine lokalen Zugangsdaten.

```sh
python -m esptool --chip esp32 --port "$PORT" write_flash 0x10000 firmware/vitoligno150s-app.bin
```

Mit dem Update von 1.0 auf 1.1 startet der Webserver automatisch. Die Firmware verwendet die vorhandenen WLAN- und MQTT-Einstellungen. Ein früher gesetztes Webpasswort wird ignoriert.

Wenn sich die WLAN- oder MQTT-Zugangsdaten ändern, die Netzkonfiguration wie in Schritt 2 neu erzeugen und nur die Netzpartition schreiben.

```sh
python -m esptool --chip esp32 --port "$PORT" write_flash 0x190000 "$HOME/.config/vitoligno/netz.bin"
```

## Weboberfläche öffnen

Nach dem Neustart im MQTT-Topic `vitoligno150s/state` das Feld `ip` ablesen oder den Adapter mit dem Hostnamen `vitoligno-150s` in der Geräteliste des Routers suchen. Im selben Heimnetz `http://<Adapter-IP>/` öffnen. Die Seite zeigt Kessel-, Verbrennungs- und Pufferwerte sowie die Verbindungsdiagnose. Auch ohne Verbindung zum Kessel ist der Suchlauf des Adapters sichtbar.

Die Rohdaten stehen unter `http://<Adapter-IP>/state` als JSON bereit. Seit Version 1.1 erfordern beide Adressen keine Anmeldung. Erscheint nach einem Update eine Passwortabfrage, die Adapter-IP und den Wert `firmware` in der aktuellen MQTT-Meldung prüfen.
