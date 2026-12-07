#!/usr/bin/env python3
"""Compile actual Growatt/ModbusMaster sources for host regression tests.

The UART counterpart is emulated; this is not hardware acceptance.
Install the firmware dependencies first with PlatformIO for ShineWifiX.
"""

from pathlib import Path
import shutil
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
SOURCE = ROOT / "SRC/ShineWiFi-ModBus"
LIBS = ROOT / ".pio/libdeps/ShineWifiX"


def run(enabled, test_name="test_modbus_write.cpp"):
    modbus = LIBS / "ModbusMaster/src"
    arduino_json = LIBS / "ArduinoJson/src"
    if not (modbus / "ModbusMaster.cpp").exists() or not arduino_json.exists():
        raise SystemExit("Install ShineWifiX dependencies with PlatformIO first.")
    with tempfile.TemporaryDirectory(prefix="growatt-modbus-test-") as folder:
        build = Path(folder)
        # Compile byte-identical production code with the public configuration;
        # quoted Config.h must never pick up private settings from the checkout.
        shutil.copyfile(SOURCE / "Growatt.cpp", build / "Growatt.cpp")
        shutil.copyfile(SOURCE / "Config.h.example", build / "Config.h")
        binary = build / "test_modbus_write"
        subprocess.run(
            [
                "g++", "-std=c++17", "-DADAPTER_DIAGNOSTICS=" + str(enabled), "-ffunction-sections", "-fdata-sections",
                "-Wl,--gc-sections", "-include", str(ROOT / "tests/support/Arduino.h"),
                "-I" + str(ROOT / "tests/support"), "-I" + str(SOURCE),
                "-I" + str(modbus), "-I" + str(arduino_json),
                str(ROOT / "tests" / test_name),
                str(build / "Growatt.cpp"), str(SOURCE / "AdapterDiagnostics.cpp"), str(modbus / "ModbusMaster.cpp"),
                "-o", str(binary),
            ],
            check=True,
        )
        return subprocess.run([str(binary)], check=False).returncode


def main():
    for enabled in (0, 1):
        result = run(enabled)
        if result:
            return result
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
