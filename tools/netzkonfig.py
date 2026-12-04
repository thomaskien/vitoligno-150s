"""Erzeugt lokal die opto_cfg-Partition für den Vitoligno-Adapter."""
import argparse
import csv
import getpass
import os
from pathlib import Path
import subprocess
import sys
import tempfile
from urllib.parse import urlsplit


def bounded(key, value, limit):
    if "\0" in value or len(value.encode("utf-8")) > limit:
        raise ValueError(f"{key}: zu lang oder enthält ein Nullzeichen (max. {limit} Bytes).")
    return value


def validate(values):
    limits = {"ssid": 32, "wifi_pass": 64, "mqtt_uri": 255, "mqtt_user": 64,
              "mqtt_pass": 128, "web_pass": 64, "ntp_host": 127, "ca_pem": 3500}
    for key, limit in limits.items():
        bounded(key, values.get(key, ""), limit)
    if not values["ssid"]:
        raise ValueError("Die SSID fehlt.")
    uri = urlsplit(values["mqtt_uri"])
    if (not values["mqtt_uri"].startswith(("mqtt://", "mqtts://")) or not uri.hostname or uri.username is not None
            or uri.password is not None or uri.path not in ("", "/") or uri.query or uri.fragment
            or any(c.isspace() for c in values["mqtt_uri"])):
        raise ValueError("Broker als mqtt://host:port oder mqtts://host:port ohne Zugangsdaten angeben.")
    if uri.port == 0:
        raise ValueError("Broker-Port muss zwischen 1 und 65535 liegen.")
    if values["mqtt_pass"] and not values["mqtt_user"]:
        raise ValueError("Bitte den MQTT-Benutzernamen für das Passwort eintragen.")
    if uri.scheme == "mqtts" and not values.get("ntp_host"):
        raise ValueError("Für die Zertifikatsprüfung ist ein erreichbarer NTP-Server nötig.")


def generate(values, output, replace=False):
    validate(values)
    # Private working directory, including the intermediate cleartext CSV.
    with tempfile.TemporaryDirectory(prefix="vitoligno-nvs-") as tmp:
        csv_path = Path(tmp) / "config.csv"
        with csv_path.open("w", encoding="utf-8", newline="") as stream:
            writer = csv.writer(stream)
            writer.writerow(["key", "type", "encoding", "value"])
            writer.writerow(["network", "namespace", "", ""])
            for key, value in values.items():
                if value:
                    writer.writerow([key, "data", "string", value])
        partition = Path(tmp) / "config.bin"
        subprocess.run([sys.executable, "-m", "esp_idf_nvs_partition_gen", "generate",
                        str(csv_path), str(partition), "0x6000"], check=True)
        data = partition.read_bytes()
        if len(data) != 0x6000:
            raise ValueError("Konfigurationspartition hat die falsche Größe.")
        # Publish only a complete private image, also when a new password replaces an old one.
        with tempfile.TemporaryDirectory(prefix=".opto-", dir=output.parent) as stage:
            staged = Path(stage) / "netz.bin"
            fd = os.open(staged, os.O_CREAT | os.O_EXCL | os.O_WRONLY, 0o600)
            with os.fdopen(fd, "wb") as target:
                target.write(data)
            if replace:
                os.replace(staged, output)
            else:
                os.link(staged, output)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("ausgabe", type=Path, help="Neue private BIN-Datei außerhalb von iCloud")
    parser.add_argument("--bearbeiten", action="store_true", help="Bei vorhandener Konfiguration Ersetzen anbieten")
    args = parser.parse_args()
    output = args.ausgabe.expanduser()
    replace = output.exists() and args.bearbeiten
    if replace:
        if input("Die gespeicherten Netzwerkdaten neu eingeben und ersetzen? [j/N] ").strip().lower() != "j":
            return
    elif output.exists():
        sys.exit(f"Die Ausgabedatei existiert bereits: {output}")
    values = {
        "ssid": input("WLAN-Name (2,4 GHz): "),
        "wifi_pass": getpass.getpass("WLAN-Passwort: "),
        "mqtt_uri": input("Eigener MQTT-Broker (z. B. mqtt://mqtt.example.org:1883): ").strip(),
        "mqtt_user": input("MQTT-Benutzer (optional): "),
    }
    values["mqtt_pass"] = getpass.getpass("MQTT-Passwort: ") if values["mqtt_user"] else ""
    values["web_pass"] = getpass.getpass("Eigenes Passwort für lokale HTTP-Ansicht (leer = aus): ")
    if values["mqtt_uri"].startswith("mqtts://"):
        values["ntp_host"] = input("NTP-Server für die TLS-Zeitprüfung: ").strip()
        ca_path = input("Eigene Broker-CA als PEM-Datei (leer = Standard-Zertifikatsstellen): ").strip()
        if ca_path:
            values["ca_pem"] = Path(ca_path).expanduser().read_text(encoding="ascii")
    generate(values, output, replace)
    print(f"Netzkonfiguration gespeichert: {output}")


if __name__ == "__main__":
    try:
        main()
    except (ValueError, OSError, subprocess.CalledProcessError) as exc:
        sys.exit(str(exc))
