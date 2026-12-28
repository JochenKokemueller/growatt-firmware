"""Bounded read recovery for the seasonal battery CLI."""
import re
import time
from urllib.parse import urlencode

from diagnostics.admin_client import AdminClient, AdminClientError, AdminTransportError

READ_ATTEMPTS = 3
RETRY_DELAY_SECONDS = 1
COMMAND_BUDGET_SECONDS = 120
REGISTER_PATH = "/postQueryModbus"


class UnconfirmedWriteError(AdminClientError):
    """The action POST was started but its response was lost."""


class _RegisterUnavailable(AdminClientError):
    """The known register-read failure from the verified adapter."""


class _BudgetClient(AdminClient):
    def __init__(self, url, credentials):
        super().__init__(url, credentials)
        self.deadline = time.monotonic() + COMMAND_BUDGET_SECONDS
        self.writes_attempted = 0
        self.sending_action = False

    def remaining(self):
        remaining = self.deadline - time.monotonic()
        if remaining <= 0:
            raise AdminClientError("Command time budget exhausted")
        return remaining

    def _connection_timeout(self):
        return min(super()._connection_timeout(), self.remaining())

    def _before_send(self, method, path):
        self.connection.sock.settimeout(self._connection_timeout())
        # Only the existing post_action can put a POST here with a verified
        # connection and an authenticated, token-bearing request.
        if method == "POST" and path == REGISTER_PATH and self.sending_action:
            self.writes_attempted += 1

    def _request(self, *args, **kwargs):
        self.remaining()
        response = super()._request(*args, **kwargs)
        self.remaining()
        return response


class BatteryTransport:
    def __init__(self, device, credentials):
        self.device = device
        self.client = _BudgetClient(device["url"], credentials)
        self.read_retries = 0
        self.connections_verified = 0
        self.writes_reconciled = 0
        self.grid_charge_settle_reads = 0

    def __enter__(self):
        return self

    def __exit__(self, *args):
        self.close()

    def close(self):
        self.client.close()

    @property
    def content_type(self):
        return self.client.content_type

    def stats(self):
        return {
            "read_retries": self.read_retries,
            "connections_verified": self.connections_verified,
            "writes_attempted": self.client.writes_attempted,
            "writes_reconciled": self.writes_reconciled,
            "grid_charge_settle_reads": self.grid_charge_settle_reads,
        }

    def _verify_connection(self):
        self.client.remaining()
        connection = self.client.connection
        if not self.client.verified or connection is None or connection.sock is None:
            self.client.close()
            self.client.verify_identity(self.device["mac"], self.device["build_id"])
            self.connections_verified += 1
            if self.client.connection.sock is None:
                self.client.close()
                raise AdminTransportError("Verified connection closed")

    def _wait_for_retry(self):
        if self.client.remaining() <= RETRY_DELAY_SECONDS:
            raise AdminClientError("Command time budget exhausted")
        time.sleep(RETRY_DELAY_SECONDS)

    def _retry_read(self, operation):
        for attempt in range(READ_ATTEMPTS):
            try:
                return operation()
            except (AdminTransportError, _RegisterUnavailable):
                if attempt + 1 == READ_ATTEMPTS:
                    raise
                self._wait_for_retry()
                self.read_retries += 1

    def read_register(self, address, table="H", *, after_grid_charge_settle=False):
        if table not in ("H", "I") or type(address) is not int or not 0 <= address <= 65535:
            raise AdminClientError("Invalid register read")
        body = urlencode({"operation": "R", "registerType": table,
                          "type": "16b", "reg": address, "val": ""}).encode()
        register_type = "Input" if table == "I" else "Holding"
        unavailable = f"Read 16b {register_type} register {address} impossible - not connected?".encode()

        def read_once():
            self._verify_connection()
            status, raw = self.client._request("POST", REGISTER_PATH, body,
                                              "application/x-www-form-urlencoded", authenticated=False)
            if status != 200 or self.content_type != "text/plain":
                raise AdminClientError("Unexpected register response")
            if raw == unavailable:
                raise _RegisterUnavailable("Register read unavailable")
            if not re.fullmatch(rb"[0-9]{1,5}", raw) or int(raw) > 65535:
                raise AdminClientError("Invalid register value")
            return int(raw)

        if after_grid_charge_settle:
            if address != 3049 or table != "H":
                raise AdminClientError("Invalid grid charge confirmation")
            self._wait_for_retry()
            self.grid_charge_settle_reads += 1
            return read_once()
        return self._retry_read(read_once)

    def post_action_once(self, path, body, content_type):
        if path != REGISTER_PATH or content_type != "text/plain":
            raise AdminClientError("Invalid battery action")
        self._retry_read(self._verify_connection)
        previous = self.client.writes_attempted
        self.client.sending_action = True
        try:
            return self.client.post_action(path, body, content_type)
        except AdminTransportError:
            if self.client.writes_attempted > previous:
                raise UnconfirmedWriteError("Write response was lost") from None
            raise
        finally:
            self.client.sending_action = False
