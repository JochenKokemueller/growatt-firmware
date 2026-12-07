#!/usr/bin/env python3
"""Build a private, separate ESP8266 bench image without changing production SRC."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT))
from diagnostics.admin_client import load_credentials
from diagnostics.build_secure_adapter import derive_configuration
from diagnostics.build_adapter_probe import copy_public_libraries,public_library_hashes


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def main():
    parser=argparse.ArgumentParser();parser.add_argument('--credentials-file',type=Path,required=True);args=parser.parse_args()
    credentials=load_credentials(args.credentials_file,'UsbTestboard')
    os.umask(0o077)
    source = ROOT / "SRC/ShineWiFi-ModBus"
    before = {str(p.relative_to(source)): digest(p) for p in source.rglob("*") if p.is_file()}
    private = ROOT / "firmware-private/portal-bench"
    private.parent.mkdir(mode=0o700,exist_ok=True);private.parent.chmod(0o700)
    private.mkdir(parents=True, exist_ok=False, mode=0o700)
    copied = private / "src"
    shutil.copytree(source, copied)
    copied.chmod(0o700)
    library_hashes=copy_public_libraries(ROOT,private/'lib')
    (copied/"Config.h").write_bytes(derive_configuration((copied/"Config.h").read_bytes(),credentials))
    for path in copied.rglob("*"):
        path.chmod(0o700 if path.is_dir() else 0o600)
    sketch = copied / "ShineWiFi-ModBus.ino"
    text = sketch.read_text()
    changes = [
        ('#include <WiFiManager.h>', '#include <WiFiManager.h>\n#include "portal_probe.h"'),
        ('WiFiManager wm;', 'WiFiManager wm;\nPortalProbe portalProbe;'),
        ('    Log.println("Setup()");', '    portalProbe.install(securePortal, adminAccess, httpServer);\n    Log.println("Setup()");'),
        ('void loop()\n{', 'void loop()\n{\n    portalProbe.tick();'),
        ('                Log.println(F("Handle press"));',
         '                portalProbe.noteButtonTrigger();\n                Log.println(F("Handle press"));'),
    ]
    for old, new in changes:
        if text.count(old) != 1:
            raise RuntimeError("Expected exactly one injection anchor")
        text = text.replace(old, new)
    sketch.write_text(text)
    shutil.copyfile(ROOT / "diagnostics/portal_probe.h", copied / "portal_probe.h")
    build=ROOT/".pio/build-portal-bench";build.mkdir(mode=0o700)
    environment = dict(os.environ, PLATFORMIO_SRC_DIR=str(copied),
                       PLATFORMIO_LIB_DIR=str(private/'lib'),
                       PLATFORMIO_BUILD_DIR=str(ROOT / ".pio/build-portal-bench"),
                       PLATFORMIO_CORE_DIR=str(ROOT / ".platformio"))
    environment.pop("PLATFORMIO_BUILD_FLAGS",None)
    result = subprocess.run([str(ROOT / ".venv/bin/pio"), "run", "-e", "UsbTestboard"],
                            cwd=ROOT, env=environment, stdout=subprocess.PIPE,
                            stderr=subprocess.STDOUT, text=True)
    # Compiler excerpts can contain any private literal, including escaped or
    # very short credentials. Never publish compiler text through token redaction.
    raw_log = private / "compiler-private.log"
    raw_log.write_text(result.stdout)
    raw_log.chmod(0o600)
    log = ROOT / ".build-logs/portal-bench-build.log"
    log.parent.mkdir(exist_ok=True)
    after = {str(p.relative_to(source)): digest(p) for p in source.rglob("*") if p.is_file()}
    if before != after:
        raise RuntimeError("Production source tree changed during bench generation")
    if library_hashes!=public_library_hashes(ROOT):raise RuntimeError('Project libraries changed during bench build')
    metadata = {"exit_code": result.returncode, "production_sources_unchanged": True,
                "base_commit": subprocess.check_output(["git", "rev-parse", "HEAD"], cwd=ROOT, text=True).strip(),
                "log": str(log.relative_to(ROOT)),
                "injected_sketch_sha256": digest(sketch),
                "probe_header_sha256": digest(copied / "portal_probe.h")}
    if result.returncode == 0:
        image = ROOT / ".pio/build-portal-bench/UsbTestboard/firmware.bin"
        metadata.update(image=str(image.relative_to(ROOT)), bytes=image.stat().st_size,
                        sha256=digest(image))
    for path in build.rglob("*"):path.chmod(0o700 if path.is_dir() else 0o600)
    metadata["profile"]="UsbTestboard"
    metadata['compiled_library_sha256']=library_hashes
    metadata["private_credentials_applied"]=True
    public = json.dumps(metadata, indent=2) + "\n"
    log.write_text(public)
    (ROOT / ".build-logs/portal-bench-build.json").write_text(public)
    print(public, end="")
    return result.returncode


if __name__ == "__main__":
    raise SystemExit(main())
