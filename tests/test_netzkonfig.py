from pathlib import Path
import tempfile
import unittest

from tools.netzkonfig import generate, validate


def example():
    return {"ssid": "Werkbank", "wifi_pass": "beispiel,wlan", "mqtt_uri": "mqtt://mqtt.example.org:1883",
            "mqtt_user": "", "mqtt_pass": ""}


class ProvisioningTest(unittest.TestCase):
    def test_partition_and_overwrite(self):
        with tempfile.TemporaryDirectory() as name:
            target = Path(name) / "netz.bin"
            values = example()
            generate(values, target)
            data = target.read_bytes()
            self.assertNotIn(b"web_pass", data)
            self.assertEqual(len(data), 0x6000)
            self.assertEqual(target.stat().st_mode & 0o777, 0o600)
            for key in ("ssid", "wifi_pass", "mqtt_uri"):
                self.assertIn(values[key].encode() + b"\x00", data)
            with self.assertRaises(FileExistsError):
                generate(values, target)
            values["ssid"] = "Werkbank-2"
            generate(values, target, replace=True)
            self.assertIn(b"Werkbank-2\x00", target.read_bytes())

    def test_broker_required_and_tls_time(self):
        values = example()
        for uri in ("", "http://mqtt.example.org", "mqtt://name:pw@mqtt.example.org", "mqtt://host:65536"):
            with self.subTest(uri=uri), self.assertRaises(ValueError):
                validate(dict(values, mqtt_uri=uri))
        values["mqtt_uri"] = "mqtts://mqtt.example.org:8883"
        with self.assertRaises(ValueError):
            validate(values)
        validate(dict(values, ntp_host="ntp.example.org"))


if __name__ == "__main__":
    unittest.main()
