#!/usr/bin/env python3
"""Check sustained normal HTTP operation of the disconnected USB spare board."""
import argparse
import json
import time
import urllib.request
from pathlib import Path
import sys

if __package__ in (None, ""):
    sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from diagnostics.device_targets import load_targets
from diagnostics.admin_client import AdminClient, AdminClientError, load_credentials


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--config", required=True, type=Path)
    parser.add_argument("--duration", type=int, default=150)
    args = parser.parse_args()
    if args.duration < 150:
        parser.error("duration must be at least 150 seconds")
    try:
        inventory = load_targets(args.config)
        device = inventory["devices"]["UsbTestboard"]
        credentials = load_credentials(inventory["credentials_file"], "UsbTestboard")
        with AdminClient(device["url"], credentials) as client:
            client.verify_identity(device["mac"], device["build_id"])
    except (ValueError, AdminClientError):
        print("FAIL: expected secure USB identity unavailable", flush=True)
        return 1
    started = time.monotonic()
    samples = 0
    while True:
        try:
            with urllib.request.urlopen(device["url"].rstrip("/") + "/status", timeout=8) as response:
                if response.headers.get_content_type() != "application/json":
                    print("FAIL: expected firmware JSON content type", flush=True)
                    return 1
                status = json.load(response)
            if (type(status) is not dict or type(status.get("Mac")) is not str
                    or status["Mac"].lower() != device["mac"].lower()
                    or type(status.get("Cnt")) is not int or status["Cnt"] < 0):
                print("FAIL: expected normal firmware JSON from the USB spare board", flush=True)
                return 1
            with urllib.request.urlopen(device["url"].rstrip("/") + "/", timeout=8) as response:
                body = response.read()
            if b"WiFiManager" in body or b"/uistatus" not in body:
                print("FAIL: expected normal Growatt application page", flush=True)
                return 1
        except (OSError, ValueError) as error:
            print("FAIL: normal firmware HTTP unavailable:", type(error).__name__, flush=True)
            return 1
        samples += 1
        elapsed = time.monotonic() - started
        print(json.dumps({"elapsed_s": round(elapsed, 2), "sample": samples,
                          "mac_verified": True, "status_json_verified": True,
                          "normal_page": True}), flush=True)
        if elapsed >= args.duration:
            break
        time.sleep(min(10, args.duration - elapsed))
    try:
        with AdminClient(device["url"], credentials) as client:
            client.verify_identity(device["mac"], device["build_id"])
    except AdminClientError:
        print("FAIL: expected secure USB identity unavailable at completion", flush=True)
        return 1
    print("PASS: normal USB firmware HTTP remained available for at least 150 seconds")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
