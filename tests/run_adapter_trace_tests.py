#!/usr/bin/env python3
"""Compile the actual bounded trace recorder on the host."""
from pathlib import Path
import subprocess
import tempfile
ROOT = Path(__file__).resolve().parents[1]
def main():
    with tempfile.TemporaryDirectory(prefix="adapter-trace-") as directory:
        binary = Path(directory) / "trace-test"
        result = subprocess.run(["g++", "-std=c++17", "-Wall", "-Wextra", "-Werror", "-I" + str(ROOT / "SRC/ShineWiFi-ModBus"), str(ROOT / "tests/test_adapter_trace.cpp"), "-o", str(binary)])
        if result.returncode:
            return result.returncode
        return subprocess.run([str(binary)]).returncode
if __name__ == "__main__":
    raise SystemExit(main())
