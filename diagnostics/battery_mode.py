#!/usr/bin/env python3
"""Preview or explicitly apply supported MOD TL3-XH seasonal settings once."""
import argparse
import json
from pathlib import Path
import sys
import urllib.parse

if __package__ in (None, ""):
    sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

from diagnostics.admin_client import AdminClientError, load_credentials
from diagnostics.battery_transport import BatteryTransport, UnconfirmedWriteError
from diagnostics.device_targets import load_targets

MINIMUM_SOC_REGISTER = 3067
MINIMUM_SOC_TARGET = 10

SCHEDULE_STARTS = (3038, 3040, 3042, 3044, 3050, 3052, 3054, 3056, 3058)
HOLDING = tuple(reg for start in SCHEDULE_STARTS for reg in (start, start + 1)) + (3048, 3049)


class PlanningError(AdminClientError):
    MESSAGES = {
        "other_schedule_enabled": "Another schedule is enabled; review it before switching.",
        "unsupported_first_schedule": "The first schedule is not supported; review it before switching.",
    }

    def __init__(self, code):
        self.code = code
        super().__init__(self.MESSAGES[code])


def read_minimum_soc(client):
    minimum = client.read_register(MINIMUM_SOC_REGISTER)
    if not 1 <= minimum <= 100:
        raise AdminClientError("Invalid minimum SOC")
    return minimum


def read_state(client, *, minimum_last=False):
    state = {} if minimum_last else {MINIMUM_SOC_REGISTER: read_minimum_soc(client)}
    state.update({reg: client.read_register(reg) for reg in HOLDING})
    state[3171] = client.read_register(3171, "I")
    state[3144] = client.read_register(3144, "I")
    if minimum_last:
        state[MINIMUM_SOC_REGISTER] = read_minimum_soc(client)
    if not 1 <= state[3048] <= 100 or state[3049] not in (0, 1) or state[3171] > 100:
        raise AdminClientError("Invalid charge state")
    return state


def plan_changes(command, state):
    """Generate the fixed minimum correction before documented seasonal operations."""
    if any(state[start] & 0x8000 for start in SCHEDULE_STARTS[1:]):
        raise PlanningError("other_schedule_enabled")
    if (state[3038], state[3039]) not in ((0, 0), (40960, 5947)):
        raise PlanningError("unsupported_first_schedule")
    wanted = [(3049, (0,)), (3038, (0, 0))] if command == "summer" else [
        (3048, (100,)), (3049, (1,)), (3038, (40960, 5947))]
    wanted.insert(0, (MINIMUM_SOC_REGISTER, (MINIMUM_SOC_TARGET,)))
    return [(reg, values) for reg, values in wanted
            if any(state[reg + offset] != value for offset, value in enumerate(values))]


def describe(state):
    extra = any(state[start] & 0x8000 for start in SCHEDULE_STARTS[1:])
    pair = (state[3038], state[3039])
    mode = "mixed"
    if not extra and pair == (0, 0) and state[3049] == 0:
        mode = "summer"
    if not extra and pair == (40960, 5947) and state[3049] == 1 and state[3048] == 100:
        mode = "winter"
    return {"mode": mode, "minimum_soc_percent": state[MINIMUM_SOC_REGISTER],
            "minimum_soc_policy_met": state[MINIMUM_SOC_REGISTER] == MINIMUM_SOC_TARGET,
            "charge_target_percent": state[3048],
            "grid_charge_enabled": bool(state[3049]), "soc_percent": state[3171],
            "priority_code": state[3144], "other_schedule_enabled": extra}


def write_setting(client, address, values, *, previous=None):
    fields = {"operation": "W", "registerType": "H", "type": "16b", "reg": address,
              "val": values[0]}
    if len(values) == 2:
        fields.update(function=16, val2=values[1])
        expected = f"Wrote 2 Holding Registers starting at {address} to values {values[0]}, {values[1]}!"
    else:
        fields["function"] = 6
        expected = f"Wrote Holding Register {address} to a value of {values[0]}!"
    reconciled = False
    try:
        status, raw = client.post_action_once("/postQueryModbus", urllib.parse.urlencode(fields).encode(), "text/plain")
        if status != 200 or client.content_type != "text/plain" or raw != expected.encode():
            raise AdminClientError("Write was not confirmed")
    except UnconfirmedWriteError:
        reconciled = True
    actual = tuple(client.read_register(address + offset) for offset in range(len(values)))
    if (address == 3049 and not reconciled and previous in (0, 1)
            and actual != values and actual == (previous,)):
        # The inverter can acknowledge a grid-charge change before the
        # register exposes it. Verify the transition without sending it again.
        actual = (client.read_register(address, after_grid_charge_settle=True),)
    if actual != values:
        raise AdminClientError("Readback does not match")
    if reconciled:
        client.writes_reconciled += 1


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("command", choices=("status", "summer", "winter"))
    parser.add_argument("--config", required=True, type=Path)
    parser.add_argument("--apply", action="store_true", help="Explicitly write the displayed seasonal settings")
    args = parser.parse_args(argv)
    if args.command == "status" and args.apply:
        parser.error("--apply requires summer or winter")
    result = {"command": args.command, "apply": args.apply, "minimum_soc_target_percent": MINIMUM_SOC_TARGET,
              "writes_attempted": 0, "writes_confirmed": 0}
    transport = None
    try:
        inventory = load_targets(args.config)
        device = inventory["devices"]["Esp12FAdapter"]
        credentials = load_credentials(inventory["credentials_file"], "Esp12FAdapter")
        transport = BatteryTransport(device, credentials)
        with transport as client:
            state = read_state(client)
            result["state"] = describe(state)
            changes = [] if args.command == "status" else plan_changes(args.command, state)
            result["plan"] = [{"register": reg, "values": list(values)} for reg, values in changes]
            if args.apply:
                result.pop("state")
                for reg, values in changes:
                    write_setting(client, reg, values, previous=state[reg])
                    result["writes_confirmed"] += 1
                state = read_state(client, minimum_last=True)
                result["state"] = describe(state)
                if state[MINIMUM_SOC_REGISTER] != MINIMUM_SOC_TARGET:
                    raise AdminClientError("Final minimum SOC does not match")
                if result["state"]["mode"] != args.command:
                    raise AdminClientError("Final mode settings do not match")
            result["state"] = describe(state)
        result.update(transport.stats())
        result["outcome"] = "verified" if args.apply else "read_only"
        print(json.dumps(result, sort_keys=True))
        return 0
    except PlanningError as error:
        result.update(transport.stats())
        result.update(outcome="no_write_attempted", error_code=error.code, error=str(error))
        print(json.dumps(result, sort_keys=True))
        return 1
    except (OSError, ValueError, TypeError, KeyError, AdminClientError):
        if transport is not None:
            result.update(transport.stats())
        result["outcome"] = "partial_change_possible" if result["writes_attempted"] else "no_write_attempted"
        result["error"] = "Operation failed. Read the device state before any new action."
        print(json.dumps(result, sort_keys=True))
        return 1


if __name__ == "__main__":
    raise SystemExit(main())
