# Register, MQTT und Diagnose

## Messzyklus

Beim Start synchronisiert sich die optische UART zunächst mit P300. Bleibt die Identifikation aus, probiert die Firmware nach etwa zehn Sekunden KW und wechselt bei weiteren Fehlversuchen zwischen beiden Protokollen. Jede reguläre Messung beginnt mit vier Bytes ab `0x00F8`. Die ersten zwei Bytes ergeben die Gerätekennung (High-Byte zuerst), die nächsten zwei Hardware- und Softwareindex. Das Profil wird bei `0x2035` freigegeben. Bei einer anderen Kennung meldet der Adapter `wrong_controller`.

Bei erfolgreicher Basismessung startet etwa jede Minute ein Zyklus. Messwerte mit zwei Bytes sind Little Endian. Temperaturwerte sind vorzeichenbehaftet, Prozentwerte, Drehzahl, Statuscode und Stundenzähler vorzeichenlos.

| MQTT-Topic ab `vitoligno150s/` | Schlüssel in `state` | Register | Bytes | Format |
| --- | --- | --- | --- | --- |
| `kesseltemperatur` | `boiler_c` | `0x0B12` | 2 | Rohwert / 10 °C |
| `abgastemperatur` | `flue_c` | `0x0B16` | 2 | Rohwert / 10 °C |
| `restsauerstoff` | `oxygen_pct` | `0x0B18` | 2 | Rohwert / 10 % O₂ |
| `sekundaerluftklappe` | `flap_pct` | `0x0B1B` | 1 | % |
| `geblaese_ist` | `fan_rpm` | `0x0B1E` | 2 | U/min |
| `betriebsphase` | `operating_phase` | `0x5158` | 2 | Bezeichnung aus der Phasentabelle, sonst Hex-Code |
| `relative_leistung` | `relative_power_pct` | `0x0B20` | 1 | % |
| `volllaststunden` | `full_load_hours` | `0x5104` | 2 | h |
| `puffertemperatur_oben` | `buffer_top_c` | `0x0810` | 2 | Rohwert / 10 °C |
| `puffertemperatur_mitte` | `buffer_middle_c` | `0x0812` | 2 | Rohwert / 10 °C |
| `puffertemperatur_unten` | `buffer_bottom_c` | `0x0820` | 2 | Rohwert / 10 °C |
| `puffertemperatur_mittel` | `buffer_mean_c` | `0x0826` | 2 | Rohwert / 10 °C |
| `pufferladezustand` | `buffer_charge_pct` | `0x5112` | 1 | % |

Als Diagnose liest die Firmware zusätzlich den Status der Lambdasonde (`0x0834`), die konfigurierte Anzahl der Puffersensoren (`0x5800`) und bei Bedarf den Status von Pufferfühler 3 (`0x0835`). Eine konfigurierte Fühlerzahl von null unterdrückt die Pufferwerte. Die Namen der Einzelwerte sind für den Aufbau mit drei Pufferfühlern gewählt. [Implementierung und Phasentabelle](../src/profile.c)

## Status auswerten

`state` erscheint als JSON. `status=measured` bedeutet, dass sowohl Kessel- als auch Abgastemperatur erfolgreich gelesen wurden. Erfolgreich gelesene Zusatzwerte bleiben gültig, wenn ein anderer Zusatzwert ausfällt. Bei einem solchen Ausfall erscheint für diesen Einzelwert die Nutzlast `null`, im JSON der Wert `null` und unter `optional_errors` der Grund. Ein gültiger Stillstand bleibt der Zahlenwert `0`.

| Feld | Bedeutung |
| --- | --- |
| `status`, `error`, `address` | Stand der optischen Verbindung, Ergebnis der Basismessung und ggf. betroffenes Register |
| `seq`, `uptime_s`, `age_s` | Zustandsnummer seit Start, Laufzeit und Alter des aktuellen Zustands. Wiederholte Statusmeldungen können dieselbe Messung enthalten. |
| `controller_id`, `hw`, `sw`, `protocol` | Gerätekennung, Hardware- und Softwareindex sowie aktuell verwendetes oder versuchtes Protokoll |
| `rx_bytes` | Empfangene UART-Bytes seit dem Start, einschließlich unvollständiger Telegramme |
| `firmware`, `ip`, `wifi_rssi_dbm`, `mqtt_online` | Firmwareversion, lokale IP-Adresse, WLAN-Signalstärke und Brokerverbindung |

Während `starting`, `probing`, `wrong_controller` und `read_error` sind die Messwerte im JSON `null`. Eine ältere erfolgreiche Messung wird nach mehr als 75 Sekunden als `stale` ausgewiesen, falls sie dann noch der aktuelle Zustand ist. Bei einer gescheiterten Basismessung wird nur der Status aktualisiert. Ein empfangender Client kann seine Anzeige deshalb über `state`, das Alter und `availability` aktualisieren.

## Typische Beobachtungen

| Beobachtung | Einordnung und nächster Prüfschritt |
| --- | --- |
| Keine Nachricht auf `vitoligno150s/#` | Stromversorgung und Router-DHCP prüfen. Der WLAN-Hostname lautet `vitoligno-150s`. Broker-URI und Veröffentlichungsrecht kontrollieren. Bei TLS auch Uhrzeitquelle und Zertifikatskette prüfen. |
| `online`, dann `no_enq` und `rx_bytes=0` | WLAN und Broker sind erreichbar. Der erwartete optische Bereitschaftsimpuls fehlt. Am Schreibtisch ist das zu erwarten. Am Kessel Sitz und Ausrichtung sowie am Adapter GND und den Empfangspfad zu GPIO16 kontrollieren. |
| Empfangene Bytes, aber `sync_failed`, `bad_checksum` oder `unexpected_reply` | RX empfängt Daten. Ausrichtung, optische Trennung der beiden Bauteile sowie RX/TX-Belegung mit dem Bauplan vergleichen. |
| `wrong_controller` | Die empfangene Gerätekennung in `controller_id` mit der unterstützten Ecotronic vergleichen. |
| Einzelner Wert `null` | `optional_errors` nennt den betroffenen JSON-Schlüssel. Beispiele sind `not_configured`, `sensor_unavailable`, `invalid_value`, `reply_timeout` oder `lost_session`. |
| Zwei unterschiedliche IPs wechseln in `state` | Zwei Adapter senden unter demselben Präfix. Zur eindeutigen Zuordnung einen Adapter am betreffenden Broker betreiben. |

Die Protokollbeschreibung und der ursprüngliche Registerkatalog sind in den [Quellenhinweisen](../NOTICE.md) verlinkt.
