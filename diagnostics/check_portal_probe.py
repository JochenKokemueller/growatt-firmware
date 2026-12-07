#!/usr/bin/env python3
"""Check the real USB testboard's read-only diagnostic endpoint."""

import argparse
import json
import urllib.error
import urllib.request
import sys
from pathlib import Path


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--url", required=True)
    parser.add_argument('--credentials-file',type=Path)
    args = parser.parse_args()
    try:
        if args.credentials_file:
            sys.path.insert(0,str(Path(__file__).resolve().parents[1]))
            from diagnostics.admin_client import AdminClient,AdminClientError,load_credentials
            from diagnostics.check_adapter_probe import unique_object
            try:
                with AdminClient(args.url,load_credentials(args.credentials_file,'UsbTestboard')) as client:
                    status,raw=client._request('GET','/__bench')
                    if status!=200:raise ValueError('Protected bench unavailable')
                    body=json.loads(raw,object_pairs_hook=unique_object)
            except AdminClientError:raise ValueError('Protected bench unavailable') from None
        else:
            with urllib.request.urlopen(args.url.rstrip("/") + "/__bench", timeout=8) as r:
                body = json.load(r)
    except (OSError, ValueError) as error:
        print("FAIL: bench measurement endpoint unavailable:", type(error).__name__)
        return 1
    integers = {"chip_id", "a0", "free_heap", "max_block", "uptime_ms", "portal_entries",
                "loop_count", "button_triggers", "trigger_a0_sample"}
    if type(body) is not dict or set(body) != integers | {"bench"}:
        print("FAIL: unexpected measurement schema")
        return 1
    if body.get("bench") is not True or body.get("chip_id") != 0x0E4EA1:
        print("FAIL: response is not from the expected instrumented USB board")
        return 1
    for key in integers:
        if type(body.get(key)) is not int:
            print("FAIL: missing integer measurement:", key)
            return 1
    if not (0 <= body["a0"] <= 1023 and body["free_heap"] > 0
            and 0 < body["max_block"] <= body["free_heap"]
            and -1 <= body["trigger_a0_sample"] <= 1023
            and all(body[k] >= 0 for k in ["uptime_ms", "portal_entries", "loop_count",
                                         "button_triggers"])):
        print("FAIL: invalid ADC or heap measurement")
        return 1
    print(json.dumps(body, sort_keys=True))
    print("PASS: real testboard ADC, heap and transition measurements received")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
