"""Private target inventory validation, using synthetic device identities."""
import copy
import json
from pathlib import Path
import tempfile
import unittest

from diagnostics.device_targets import load_targets


def inventory(url="http://192.0.2.10"):
    return {"schema": 1, "credentials_file": "credentials.json", "devices": {
        "Esp12FAdapter": {"url": url, "mac": "02:00:00:00:00:01", "build_id": "secure-example-produktiv"},
        "UsbTestboard": {"url": "http://192.0.2.20", "mac": "02:00:00:00:00:02", "build_id": "secure-example-usb"}}}


def write_fixture_identities(directory):
    path = Path(directory) / "device-identities.json"
    path.write_text(json.dumps({"schema": 1, "devices": {
        "UsbTestboard": "02:00:00:00:00:02", "Esp12FAdapter": "02:00:00:00:00:01"}}))
    path.chmod(0o600)
    return path


class TargetTests(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.path = Path(self.tmp.name) / "targets.json"

    def save(self, data):
        self.path.write_text(json.dumps(data))
        self.path.chmod(0o600)
        write_fixture_identities(self.path.parent)

    def test_valid_inventory_resolves_relative_credentials(self):
        self.save(inventory())
        result = load_targets(self.path)
        self.assertEqual(result["credentials_file"], self.path.parent / "credentials.json")
        self.assertEqual(result["devices"]["Esp12FAdapter"]["mac"], "02:00:00:00:00:01")

    def test_bad_permissions_and_symlinks_rejected(self):
        self.save(inventory())
        self.path.chmod(0o644)
        with self.assertRaises(ValueError):
            load_targets(self.path)
        self.path.chmod(0o600)
        alias = self.path.parent / "alias.json"
        alias.symlink_to(self.path)
        with self.assertRaises(ValueError):
            load_targets(alias)
        self.path.parent.chmod(0o755)
        with self.assertRaises(ValueError):
            load_targets(self.path)

    def test_schema_roles_duplicate_devices_and_urls_rejected(self):
        variants = []
        data = inventory(); data["schema"] = True; variants.append(data)
        data = inventory(); data["extra"] = "private"; variants.append(data)
        data = inventory(); data["devices"]["UsbTestboard"]["mac"] = data["devices"]["Esp12FAdapter"]["mac"]; variants.append(data)
        data = inventory(); data["devices"]["UsbTestboard"]["url"] = data["devices"]["Esp12FAdapter"]["url"]; variants.append(data)
        data = inventory(); data["devices"]["UsbTestboard"]["build_id"] = "secure-example-produktiv"; variants.append(data)
        for url in ["http://user:password@example.org", "http://example.org/path", "file:///private", "http://example.org/#x", "http://example.org:99999"]:
            data = inventory(url); variants.append(data)
        for data in variants:
            self.save(data)
            with self.subTest(data=data), self.assertRaises(ValueError):
                load_targets(self.path)

    def test_duplicate_json_keys_rejected(self):
        self.save(inventory())
        self.path.write_text(self.path.read_text().replace('"schema": 1', '"schema": 1, "schema": 1'))
        with self.assertRaises(ValueError):
            load_targets(self.path)

    def test_swapped_url_and_mac_pairs_rejected_against_independent_identities(self):
        data = inventory()
        usb, production = data["devices"]["UsbTestboard"], data["devices"]["Esp12FAdapter"]
        for key in ("url", "mac"):
            usb[key], production[key] = production[key], usb[key]
        self.save(data)
        with self.assertRaises(ValueError): load_targets(self.path)

    def test_missing_or_unprotected_identity_anchor_rejected(self):
        self.save(inventory())
        lock = self.path.parent / "device-identities.json"
        lock.unlink()
        with self.assertRaises(ValueError): load_targets(self.path)
        write_fixture_identities(self.path.parent).chmod(0o644)
        with self.assertRaises(ValueError): load_targets(self.path)
