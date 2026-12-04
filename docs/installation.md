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
- Ein eigenes **Webpasswort** aktiviert die Weboberfläche. Bei leerem Feld bleibt sie ausgeschaltet. Die Anmeldung verwendet HTTP Basic über unverschlüsseltes HTTP und ist für das vertrauenswürdige Heimnetz vorgesehen.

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

## Weboberfläche nachträglich aktivieren

1. Im Projektordner unter macOS `WLAN-einrichten.command` öffnen oder den Konfigurationsbefehl aus Schritt 2 ausführen. Beim Ersetzen einer vorhandenen `netz.bin` mit `j` bestätigen und die bisherigen WLAN- und MQTT-Daten erneut eingeben. Bei der Frage **„Eigenes Passwort für lokale HTTP-Ansicht (leer = aus)“** das gewünschte Webpasswort eingeben.
2. Den Kopf per USB anschließen und im Terminal wie in Schritt 3 seinen Port als `PORT` setzen. In der Python-Umgebung aus Schritt 1 ausschließlich die Netzpartition schreiben. Derselbe Befehl gilt auch für spätere Änderungen der Zugangsdaten.

   ```sh
   python -m esptool --chip esp32 --port "$PORT" write_flash 0x190000 "$HOME/.config/vitoligno/netz.bin"
   ```

3. Nach dem Neustart im MQTT-Topic `vitoligno150s/state` das Feld `ip` ablesen. Alternativ zeigt der Router den Adapter mit dem Hostnamen `vitoligno-150s`. Im selben Heimnetz `http://<Adapter-IP>/` öffnen und mit `vitoligno` und dem Webpasswort anmelden. Für die JSON-Ansicht `http://<Adapter-IP>/state` aufrufen.

Erscheint eine Passwortabfrage, ist der Webserver erreichbar. Ein HTTP-Status `401` nach der Eingabe weist auf falsche Anmeldedaten hin. Wird die Verbindung trotz aktueller MQTT-Meldungen abgelehnt, die IP aus `state` mit der Browseradresse vergleichen und prüfen, ob die Netzkonfiguration mit gesetztem Webpasswort auf diesen Kopf geschrieben wurde.
