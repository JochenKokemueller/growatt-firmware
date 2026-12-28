"""Check the time budget without waiting in real time."""
import unittest
from unittest.mock import patch

from diagnostics.admin_client import AdminClientError
from test_adapter_probe_checker import VALID


class BudgetTests(unittest.TestCase):
    def make_transport(self):
        from diagnostics import battery_transport
        cls = getattr(battery_transport, "BatteryTransport", None)
        self.assertIsNotNone(cls)
        device = dict(url="http://127.0.0.1:1", mac=VALID["mac"], build_id=VALID["build_id"])
        return cls(device, {"username": "admin", "password": "A" * 32})

    def test_request_ceiling_and_expired_budget(self):
        with patch("time.monotonic", side_effect=[10, 10, 129.5, 130, 130]):
            with self.make_transport() as transport:
                self.assertEqual(transport.client._connection_timeout(), 8)
                self.assertEqual(transport.client._connection_timeout(), 0.5)
                with self.assertRaisesRegex(AdminClientError, "budget"):
                    transport.read_register(3067)
                with self.assertRaisesRegex(AdminClientError, "budget"):
                    transport.post_action_once("/postQueryModbus", b"", "text/plain")
                self.assertIsNone(transport.client.connection)

    def test_retry_wait_uses_one_second_and_respects_budget(self):
        with patch("time.monotonic", side_effect=[0, 100, 119.5]):
            with patch("time.sleep") as sleep, self.make_transport() as transport:
                transport._wait_for_retry()
                sleep.assert_called_once_with(1)
                with self.assertRaisesRegex(AdminClientError, "budget"):
                    transport._wait_for_retry()
                sleep.assert_called_once_with(1)
