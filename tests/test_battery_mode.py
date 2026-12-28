"""Exercise the complete CLI against a real local HTTP server; never a board."""
import base64
import copy
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import json
from pathlib import Path
import socket
import subprocess
import sys
import tempfile
import threading
import unittest
from unittest.mock import patch
from urllib.parse import parse_qs

from test_adapter_probe_checker import VALID
from test_device_targets import inventory, write_fixture_identities

ROOT = Path(__file__).resolve().parents[1]
SCHEDULE_STARTS = (3038, 3040, 3042, 3044, 3050, 3052, 3054, 3056, 3058)


class BatteryModeTests(unittest.TestCase):
    def setUp(self):
        owner = self
        self.registers = {reg: 0 for start in SCHEDULE_STARTS for reg in (start, start + 1)}
        self.registers.update({3048: 80, 3049: 0, 3067: 10, 3171: 55, 3144: 0})
        self.requests = []; self.writes = []; self.tokens = []; self.token = None
        self.reads = []; self.final_minimum_drift = None
        self.failure = None; self.fail_number = 1; self.wrong_mac = False
        self.transient_reads = {}
        self.disconnect_reads = {}
        self.close_status_count = 0
        self.change_identity_on_reconnect = None
        self.token_disconnect = False
        self.readback_failures = 0
        self.h3049_readback_values = []
        self.before_reply = None
        self.reported_mac = "02:00:00:00:00:01"
        self.reported_build = "secure-example-produktiv"
        class Handler(BaseHTTPRequestHandler):
            protocol_version = "HTTP/1.1"
            def reply(self, body, mime="application/json", status=200):
                if owner.before_reply:
                    owner.before_reply(self.path)
                body = body.encode(); self.send_response(status)
                self.send_header("Content-Type", mime); self.send_header("Content-Length", str(len(body)))
                self.end_headers(); self.wfile.write(body)
            def disconnect(self):
                self.close_connection = True
                self.connection.shutdown(socket.SHUT_RDWR)

            def do_GET(self):
                owner.requests.append((self.path, self.headers.get("Authorization"), self.client_address))
                if self.path == "/status":
                    reconnect = sum(req[0] == "/status" for req in owner.requests) > 1
                    wrong = owner.wrong_mac or (reconnect and owner.change_identity_on_reconnect == "mac")
                    self.reply(json.dumps({"Mac": "02:00:00:00:00:09" if wrong else owner.reported_mac, "Cnt": 1}))
                    if owner.close_status_count:
                        owner.close_status_count -= 1
                        self.disconnect()
                    return
                expected = "Basic " + base64.b64encode(b"admin:" + b"C" * 32).decode()
                if self.headers.get("Authorization") != expected:
                    self.reply("denied", "text/plain", 401); return
                if self.path == "/__adapter_diag":
                    data = copy.deepcopy(VALID); data.update(mac=owner.reported_mac, build_id=owner.reported_build)
                    if owner.change_identity_on_reconnect == "build" and sum(req[0] == "/status" for req in owner.requests) > 1:
                        data["build_id"] = "secure-wrong-produktiv"
                    self.reply(json.dumps(data)); return
                if self.path == "/admin/token":
                    if owner.token_disconnect:
                        self.disconnect()
                        return
                    owner.token = f"{len(owner.tokens) + 1:032x}"; owner.tokens.append(owner.token)
                    self.reply(json.dumps({"token": owner.token})); return
                self.reply("not found", "text/plain", 404)
            def do_POST(self):
                fields = parse_qs(self.rfile.read(int(self.headers["Content-Length"])).decode(), keep_blank_values=True)
                operation = fields["operation"][0]; reg = int(fields["reg"][0])
                if operation == "R":
                    owner.reads.append(reg)
                    if owner.disconnect_reads.get(reg, 0):
                        owner.disconnect_reads[reg] -= 1
                        self.disconnect()
                        return
                    failing_readback = owner.writes and reg == owner.writes[-1][0] and owner.readback_failures
                    if owner.transient_reads.get(reg, 0) or failing_readback:
                        if failing_readback:
                            owner.readback_failures -= 1
                        else:
                            owner.transient_reads[reg] -= 1
                        table = "Input" if fields["registerType"] == ["I"] else "Holding"
                        self.reply(f"Read 16b {table} register {reg} impossible - not connected?", "text/plain")
                        return
                    if owner.failure == "read": self.reply("PRIVATE_RESPONSE_SENTINEL", "text/plain"); return
                    if reg == 3049 and owner.writes and owner.writes[-1][0] == 3049 and owner.h3049_readback_values:
                        value = owner.h3049_readback_values.pop(0)
                        if value is None:
                            self.disconnect()
                        else:
                            self.reply(str(value), "text/plain")
                        return
                    value = owner.registers.get(reg, "PRIVATE_RESPONSE_SENTINEL")
                    if owner.failure == "readback" and owner.writes and reg == owner.writes[-1][0]: value += 1
                    self.reply(str(value), "text/plain"); return
                owner.writes.append((reg, [int(fields["val"][0])] + ([int(fields["val2"][0])] if "val2" in fields else [])))
                if self.headers.get("X-Growatt-CSRF") != owner.token or not owner.token:
                    self.reply("token rejected", "text/plain", 403); return
                owner.token = None
                if len(owner.writes) == owner.fail_number:
                    if owner.failure == "denied": self.reply("PRIVATE_RESPONSE_SENTINEL", "text/plain", 403); return
                    if owner.failure == "lost":
                        self.close_connection = True; self.connection.shutdown(socket.SHUT_RDWR); self.connection.close(); return
                    if owner.failure == "write": self.reply("PRIVATE_RESPONSE_SENTINEL", "text/plain"); return
                values = owner.writes[-1][1]
                for offset, value in enumerate(values): owner.registers[reg + offset] = value
                if len(owner.writes) == owner.fail_number and owner.failure in ("lost_applied", "lost_partial"):
                    if owner.failure == "lost_partial":
                        owner.registers[reg + 1] = 0
                    self.disconnect()
                    return
                if reg != 3067 and owner.final_minimum_drift is not None:
                    owner.registers[3067] = owner.final_minimum_drift
                body = f"Wrote Holding Register {reg} to a value of {values[0]}!" if len(values) == 1 else f"Wrote 2 Holding Registers starting at {reg} to values {values[0]}, {values[1]}!"
                self.reply(body, "text/plain")
            def log_message(self, *args): pass
        self.server = ThreadingHTTPServer(("127.0.0.1", 0), Handler)
        thread = threading.Thread(target=self.server.serve_forever, daemon=True); thread.start()
        self.addCleanup(thread.join); self.addCleanup(self.server.server_close); self.addCleanup(self.server.shutdown)
        self.tmp = tempfile.TemporaryDirectory(); self.addCleanup(self.tmp.cleanup)
        self.config = Path(self.tmp.name) / "targets.json"
        write_fixture_identities(self.config.parent)
        self.config.write_text(json.dumps(inventory(f"http://127.0.0.1:{self.server.server_port}"))); self.config.chmod(0o600)
        creds = {"schema": 1, "devices": {"UsbTestboard": {"username": "admin", "password": "A" * 32, "ap_password": "B" * 32}, "Esp12FAdapter": {"username": "admin", "password": "C" * 32, "ap_password": "D" * 32}}}
        p = self.config.parent / "credentials.json"; p.write_text(json.dumps(creds)); p.chmod(0o600)

    def run_cli(self, command, apply=False):
        result = subprocess.run([sys.executable, str(ROOT / "diagnostics/battery_mode.py"), command, "--config", str(self.config)] + (["--apply"] if apply else []), capture_output=True, text=True, timeout=15)
        self.assertNotIn("PRIVATE_RESPONSE_SENTINEL", result.stdout + result.stderr)
        for private in ["02:00:00:00:00:01", f"http://127.0.0.1:{self.server.server_port}", str(self.config), "C" * 32]:
            self.assertNotIn(private, result.stdout + result.stderr)
        return result

    def test_status_and_preview_never_write_or_request_token(self):
        for command in ["status", "summer", "winter"]:
            result = self.run_cli(command); self.assertEqual(result.returncode, 0, result.stderr + result.stdout)
            data = json.loads(result.stdout)
            self.assertEqual(data["minimum_soc_target_percent"], 10)
            self.assertEqual(data["state"]["minimum_soc_percent"], 10)
            self.assertNotIn("reserve_limit", data)
        self.assertEqual(self.writes, []); self.assertEqual(self.tokens, [])

    def test_winter_writes_order_and_distinct_tokens(self):
        result = self.run_cli("winter", True); self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertEqual(self.writes, [(3048, [100]), (3049, [1]), (3038, [40960, 5947])])
        self.assertEqual(len(set(self.tokens)), 3)
        self.assertEqual(json.loads(result.stdout)["state"]["mode"], "winter")
        self.assertEqual(self.requests[0][1], None)
        self.assertEqual(len({x[2] for x in self.requests}), 1)

    def test_summer_turns_off_grid_charge_then_schedule_and_preserves_reserve(self):
        self.registers.update({3038: 40960, 3039: 5947, 3048: 100, 3049: 1})
        result = self.run_cli("summer", True); self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertEqual(self.writes, [(3049, [0]), (3038, [0, 0])])
        self.assertEqual(json.loads(result.stdout)["state"]["mode"], "summer")
        self.assertTrue(all(reg not in (3037, 3082) for reg, values in self.writes))

    def test_two_read_failures_recover(self):
        self.transient_reads = {3067: 2, 3171: 1}
        result = self.run_cli("status")
        self.assertEqual(result.returncode, 0, result.stdout)
        self.assertEqual(self.reads[:3], [3067] * 3)
        self.assertEqual(self.reads.count(3171), 2)
        data = json.loads(result.stdout)
        self.assertEqual(data["state"]["minimum_soc_percent"], 10)
        self.assertEqual(data["read_retries"], 3)
        self.assertEqual(self.tokens, [])

    def test_three_failed_reads_stop_before_token(self):
        self.transient_reads = {3067: 4}
        result = self.run_cli("winter", True)
        self.assertEqual(result.returncode, 1)
        self.assertEqual(self.reads, [3067] * 3)
        self.assertEqual(json.loads(result.stdout)["read_retries"], 2)
        self.assertEqual((self.tokens, self.writes), ([], []))

    def test_status_disconnect_and_lost_read_share_the_attempt_budget(self):
        self.close_status_count = 1
        self.disconnect_reads = {3067: 1}
        self.transient_reads = {3067: 1}
        result = self.run_cli("winter", True)
        self.assertEqual(result.returncode, 1)
        self.assertEqual(self.reads, [3067, 3067])
        public = [req for req in self.requests if req[0] == "/status"]
        self.assertEqual(len(public), 3)
        self.assertTrue(all(req[1] is None for req in public))
        self.assertEqual((self.tokens, self.writes), ([], []))

    def test_reconnect_checks_public_identity_before_authentication(self):
        self.disconnect_reads = {3067: 1}
        self.change_identity_on_reconnect = "mac"
        result = self.run_cli("winter", True)
        self.assertEqual(result.returncode, 1)
        self.assertEqual([req[0] for req in self.requests], ["/status", "/__adapter_diag", "/status"])
        self.assertIsNone(self.requests[-1][1])
        self.assertEqual(self.reads, [3067])
        self.assertEqual(self.writes, [])

    def test_reconnect_checks_expected_build_before_register_read(self):
        self.disconnect_reads = {3067: 1}
        self.change_identity_on_reconnect = "build"
        result = self.run_cli("winter", True)
        self.assertEqual(result.returncode, 1)
        self.assertEqual([req[0] for req in self.requests], ["/status", "/__adapter_diag"] * 2)
        self.assertEqual(self.reads, [3067])
        self.assertEqual(self.writes, [])

    def test_lost_pair_reply_after_apply_is_reconciled_once(self):
        self.registers.update({3048: 100, 3049: 1})
        self.failure = "lost_applied"
        result = self.run_cli("winter", True)
        self.assertEqual(result.returncode, 0, result.stdout)
        self.assertEqual(self.writes, [(3038, [40960, 5947])])
        self.assertEqual(json.loads(result.stdout)["writes_reconciled"], 1)
        self.assertEqual(self.reads[23:25], [3038, 3039])

    def test_lost_pair_reply_with_only_one_value_matching_stops(self):
        self.registers.update({3048: 100, 3049: 1})
        self.failure = "lost_partial"
        result = self.run_cli("winter", True)
        self.assertEqual(result.returncode, 1)
        self.assertEqual(self.writes, [(3038, [40960, 5947])])
        self.assertEqual(self.reads[23:], [3038, 3039])
        self.assertEqual(json.loads(result.stdout)["writes_confirmed"], 0)

    def test_reconciled_minimum_allows_next_planned_writes(self):
        self.registers[3067] = 9
        self.failure = "lost_applied"
        result = self.run_cli("winter", True)
        self.assertEqual(result.returncode, 0, result.stdout)
        self.assertEqual(self.writes, [(3067, [10]), (3048, [100]), (3049, [1]), (3038, [40960, 5947])])
        self.assertEqual(json.loads(result.stdout)["writes_reconciled"], 1)

    def test_three_failed_readbacks_do_not_start_another_recovery(self):
        self.failure = "lost_applied"
        self.readback_failures = 3
        result = self.run_cli("winter", True)
        self.assertEqual(result.returncode, 1)
        self.assertEqual(self.writes, [(3048, [100])])
        self.assertEqual(self.reads[23:], [3048] * 3)

    def test_token_disconnect_never_sends_action_or_starts_recovery(self):
        self.token_disconnect = True
        result = self.run_cli("winter", True)
        self.assertEqual(result.returncode, 1)
        self.assertEqual(self.writes, [])
        self.assertEqual(len(self.reads), 23)
        self.assertEqual(json.loads(result.stdout)["writes_attempted"], 0)

    def test_grid_charge_settles_after_one_old_value(self):
        self.registers.update({3038: 40960, 3039: 5947, 3048: 100, 3049: 1})
        self.h3049_readback_values = [1]
        result = self.run_cli("summer", True)
        self.assertEqual(result.returncode, 0, result.stdout)
        self.assertEqual(self.writes, [(3049, [0]), (3038, [0, 0])])
        self.assertEqual(self.reads[23:25], [3049, 3049])
        self.assertEqual(json.loads(result.stdout)["grid_charge_settle_reads"], 1)

    def test_grid_charge_settle_read_does_not_repeat_again(self):
        for second in (1, None):
            with self.subTest(second=second):
                self.registers.update({3038: 40960, 3039: 5947, 3048: 100, 3049: 1})
                self.writes.clear()
                self.reads.clear()
                self.h3049_readback_values = [1, second]
                result = self.run_cli("summer", True)
                self.assertEqual(result.returncode, 1)
                self.assertEqual(self.writes, [(3049, [0])])
                self.assertEqual(self.reads[23:], [3049, 3049])
                self.assertEqual(json.loads(result.stdout)["grid_charge_settle_reads"], 1)

    def test_grid_charge_unexpected_value_stops_immediately(self):
        self.registers.update({3038: 40960, 3039: 5947, 3048: 100, 3049: 1})
        self.h3049_readback_values = [2]
        result = self.run_cli("summer", True)
        self.assertEqual(result.returncode, 1)
        self.assertEqual(self.writes, [(3049, [0])])
        self.assertEqual(self.reads[23:], [3049])
        self.assertEqual(json.loads(result.stdout)["grid_charge_settle_reads"], 0)

    def test_grid_charge_lost_ack_keeps_strict_readback(self):
        self.registers.update({3038: 40960, 3039: 5947, 3048: 100, 3049: 1})
        self.h3049_readback_values = [1]
        self.failure = "lost_applied"
        result = self.run_cli("summer", True)
        self.assertEqual(result.returncode, 1)
        self.assertEqual(self.writes, [(3049, [0])])
        self.assertEqual(self.reads[23:], [3049])
        self.assertEqual(json.loads(result.stdout)["grid_charge_settle_reads"], 0)

    def test_expiry_during_token_post_or_readback_stops_further_requests(self):
        from diagnostics.admin_client import AdminClientError, load_credentials
        from diagnostics.battery_mode import write_setting
        from diagnostics.battery_transport import BatteryTransport
        from diagnostics.device_targets import load_targets

        targets = load_targets(self.config)
        device = targets["devices"]["Esp12FAdapter"]
        credentials = load_credentials(targets["credentials_file"], "Esp12FAdapter")
        cases = [
            ("/admin/token", 1, [], []),
            ("/postQueryModbus", 1, [(3048, [100])], []),
            ("/postQueryModbus", 2, [(3048, [100])], [3048]),
        ]
        for path, expire_on, expected_writes, expected_reads in cases:
            with self.subTest(path=path, expire_on=expire_on):
                now, seen = 0, 0
                self.writes.clear()
                self.reads.clear()

                def before_reply(request_path):
                    nonlocal now, seen
                    if request_path == path:
                        seen += 1
                        if seen == expire_on:
                            now = 120

                self.before_reply = before_reply
                with patch("time.monotonic", lambda: now), BatteryTransport(device, credentials) as transport:
                    with self.assertRaisesRegex(AdminClientError, "budget"):
                        write_setting(transport, 3048, (100,))
                    self.assertEqual(transport.stats()["writes_attempted"], len(expected_writes))
                self.assertEqual(self.writes, expected_writes)
                self.assertEqual(self.reads, expected_reads)

    def test_already_matching_state_writes_nothing(self):
        result = self.run_cli("summer", True); self.assertEqual(result.returncode, 0, result.stdout)
        self.assertEqual(self.writes, []); self.assertEqual(self.tokens, [])

    def test_other_active_schedule_refuses_before_writing(self):
        for reg in SCHEDULE_STARTS[1:]:
            self.registers[reg] = 32768
            result = self.run_cli("winter", True); self.assertNotEqual(result.returncode, 0)
            self.assertEqual(json.loads(result.stdout)["error_code"], "other_schedule_enabled")
            self.assertEqual(self.writes, []); self.registers[reg] = 0

    def test_failed_or_lost_reply_and_bad_readback_stop_without_retry(self):
        for failure, number in [("write", 1), ("write", 2), ("lost", 1), ("readback", 1)]:
            self.failure = failure; self.fail_number = number; self.writes.clear(); self.tokens.clear()
            self.registers.update({3048: 80, 3049: 0, 3038: 0, 3039: 0})
            result = self.run_cli("winter", True); self.assertNotEqual(result.returncode, 0)
            self.assertEqual(len(self.writes), number)
            self.assertEqual(json.loads(result.stdout)["outcome"], "partial_change_possible")

    def test_wrong_public_identity_never_receives_auth_or_writes(self):
        self.wrong_mac = True
        self.registers[3067] = 9
        result = self.run_cli("winter", True); self.assertNotEqual(result.returncode, 0)
        self.assertEqual(len(self.requests), 1); self.assertIsNone(self.requests[0][1])
        self.assertEqual(self.writes, [])
        self.assertEqual(self.reads, [])

    def test_bad_read_response_never_writes_or_echoes_private_body(self):
        self.failure = "read"
        result = self.run_cli("winter", True); self.assertNotEqual(result.returncode, 0)
        self.assertEqual(self.writes, [])

    def test_swapped_inventory_sends_no_request_to_either_role(self):
        data = inventory()
        data["devices"]["UsbTestboard"]["url"] = f"http://127.0.0.1:{self.server.server_port}"
        self.reported_mac = "02:00:00:00:00:02"
        self.reported_build = "secure-example-usb"
        for key in ("url", "mac"):
            usb = data["devices"]["UsbTestboard"]; production = data["devices"]["Esp12FAdapter"]
            usb[key], production[key] = production[key], usb[key]
        self.config.write_text(json.dumps(data))
        result = self.run_cli("summer", True)
        self.assertNotEqual(result.returncode, 0)
        self.assertEqual(self.requests, []); self.assertEqual(self.writes, [])

    def test_unknown_first_schedule_has_safe_specific_reason(self):
        self.registers.update({3038: 32768, 3039: 0})
        result = self.run_cli("summer", True)
        self.assertNotEqual(result.returncode, 0)
        self.assertEqual(json.loads(result.stdout)["error_code"], "unsupported_first_schedule")
        self.assertEqual(self.writes, [])

    def test_minimum_correction_precedes_both_modes_in_both_directions(self):
        for command in ["summer", "winter"]:
            for minimum in [9, 20]:
                self.writes.clear(); self.tokens.clear(); self.reads.clear()
                self.registers.update({3067: minimum, 3048: 80, 3049: 0, 3038: 0, 3039: 0})
                if command == "summer": self.registers.update({3048: 100, 3049: 1, 3038: 40960, 3039: 5947})
                result = self.run_cli(command, True)
                self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
                expected = [(3067, [10])] + ([(3049, [0]), (3038, [0, 0])] if command == "summer" else [(3048, [100]), (3049, [1]), (3038, [40960, 5947])])
                self.assertEqual(self.writes, expected)
                self.assertEqual(self.reads[0], 3067)
                self.assertEqual(len(set(self.tokens)), len(expected))
                self.assertEqual(json.loads(result.stdout)["state"]["minimum_soc_percent"], 10)

    def test_minimum_preview_plans_correction_without_writes_or_tokens(self):
        self.registers[3067] = 9
        for command in ["summer", "winter"]:
            result = self.run_cli(command)
            self.assertEqual(result.returncode, 0, result.stdout)
            self.assertEqual(json.loads(result.stdout)["plan"][0], {"register": 3067, "values": [10]})
        self.assertEqual(self.writes, []); self.assertEqual(self.tokens, [])

    def test_invalid_minimum_never_writes_or_requests_token(self):
        for value in [0, 101, True, None, "PRIVATE_RESPONSE_SENTINEL"]:
            self.registers[3067] = value
            result = self.run_cli("winter", True)
            self.assertNotEqual(result.returncode, 0)
            self.assertEqual(self.writes, []); self.assertEqual(self.tokens, [])

    def test_correction_failure_stops_before_mode_change_without_retry(self):
        for failure in ["denied", "write", "lost", "readback"]:
            self.failure = failure; self.writes.clear(); self.tokens.clear()
            self.registers.update({3067: 9, 3048: 80, 3049: 0, 3038: 0, 3039: 0})
            result = self.run_cli("winter", True)
            self.assertNotEqual(result.returncode, 0)
            self.assertEqual(self.writes, [(3067, [10])])
            data = json.loads(result.stdout)
            self.assertEqual(data["writes_attempted"], 1); self.assertEqual(data["writes_confirmed"], 0)
            self.assertEqual(data["outcome"], "partial_change_possible")

    def test_final_minimum_drift_fails_without_second_correction(self):
        for value in [9, 20, 0]:
            self.final_minimum_drift = value; self.writes.clear(); self.tokens.clear()
            self.registers.update({3067: 9, 3048: 80, 3049: 0, 3038: 0, 3039: 0})
            result = self.run_cli("winter", True)
            self.assertNotEqual(result.returncode, 0)
            self.assertEqual([x for x in self.writes if x[0] == 3067], [(3067, [10])])
            data = json.loads(result.stdout)
            self.assertEqual(data["outcome"], "partial_change_possible")
            self.assertEqual(data["writes_attempted"], len(self.writes))
            if value: self.assertEqual(data["state"]["minimum_soc_percent"], value)

    def test_other_schedule_blocks_minimum_correction_as_well(self):
        self.registers.update({3067: 9, 3040: 32768})
        result = self.run_cli("summer", True)
        self.assertNotEqual(result.returncode, 0)
        self.assertEqual(json.loads(result.stdout)["error_code"], "other_schedule_enabled")
        self.assertEqual(self.writes, []); self.assertEqual(self.tokens, [])

    def test_drift_during_final_other_register_reads_is_detected(self):
        owner = self

        class DriftingRegisters(dict):

            def get(self, key, default=None):
                if key == 3038 and len(owner.writes) == 3 and (owner.reads.count(3038) == 3):
                    self[3067] = 20
                return super().get(key, default)
        self.registers = DriftingRegisters(self.registers)
        result = self.run_cli('winter', True)
        self.assertEqual(self.registers[3067], 20)
        data = json.loads(result.stdout)
        self.assertEqual(result.returncode, 1, result.stdout)
        self.assertEqual(data['state']['minimum_soc_percent'], 20)
        self.assertFalse(data['state']['minimum_soc_policy_met'])
        self.assertEqual(data['outcome'], 'partial_change_possible')
        self.assertEqual(self.writes, [(3048, [100]), (3049, [1]), (3038, [40960, 5947])])
        self.assertEqual(self.reads[-1], 3067)

    def test_invalid_final_minimum_never_reports_initial_state_as_current(self):
        for initial, drift in [(10, 0), (9, 'PRIVATE_RESPONSE_SENTINEL')]:
            self.final_minimum_drift = drift
            self.writes.clear()
            self.tokens.clear()
            self.registers.update({3067: initial, 3048: 80, 3049: 0, 3038: 0, 3039: 0})
            result = self.run_cli('winter', True)
            data = json.loads(result.stdout)
            self.assertEqual(result.returncode, 1, result.stdout)
            self.assertNotIn('state', data)
            self.assertEqual(data['outcome'], 'partial_change_possible')
            self.assertEqual(data['writes_confirmed'], len(self.writes))
            self.assertEqual([x for x in self.writes if x[0] == 3067], [] if initial == 10 else [(3067, [10])])
