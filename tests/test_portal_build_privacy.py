"""Force a real compiler error in an isolated synthetic configuration."""
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

from private_fixture import write_fixture_credentials
ROOT = Path(__file__).resolve().parents[1]


def main():
    with tempfile.TemporaryDirectory(prefix="portal-privacy-", dir=ROOT / ".build-logs") as directory:
        fixture = Path(directory)
        shutil.copytree(ROOT / "diagnostics", fixture / "diagnostics")
        shutil.copytree(ROOT/'lib',fixture/'lib')
        shutil.copytree(ROOT / "SRC", fixture / "SRC", ignore=shutil.ignore_patterns("Config.h"))
        config = fixture / "SRC/ShineWiFi-ModBus/Config.h"
        config.write_bytes((ROOT / "SRC/ShineWiFi-ModBus/Config.h.example").read_bytes())
        with config.open("a") as handle:
            handle.write('\n#define SYNTHETIC_PASSWORD "prefix\\"SYNTHETIC_SUFFIX"\n'
                         '#error "prefix\\"SYNTHETIC_SUFFIX"\n#error "xy"\n')
        shutil.copyfile(ROOT / "platformio.ini", fixture / "platformio.ini")
        (fixture / ".venv").symlink_to(ROOT / ".venv", target_is_directory=True)
        (fixture / ".platformio").symlink_to(ROOT / ".platformio", target_is_directory=True)
        (fixture / ".pio").mkdir()
        (fixture / ".pio/libdeps").symlink_to(ROOT / ".pio/libdeps", target_is_directory=True)
        credentials=write_fixture_credentials(fixture)
        result = subprocess.run([sys.executable, str(fixture / "diagnostics/build_portal_probe.py"),"--credentials-file",str(credentials)],
                                text=True, capture_output=True)
        assert result.returncode != 0, "Synthetic compiler error must fail the real build"
        public_log = fixture / ".build-logs/portal-bench-build.log"
        assert public_log.exists(), "Public build summary must exist even on failure"
        public = public_log.read_text() + result.stdout + result.stderr
        assert "SYNTHETIC_SUFFIX" not in public, "Escaped synthetic credential leaked into public output"
        assert '#error "xy"' not in public, "Short synthetic credential leaked into public output"
        raw_log = fixture / "firmware-private/portal-bench/compiler-private.log"
        assert "SYNTHETIC_SUFFIX" in raw_log.read_text(), "Private log must retain actual compiler evidence"
        assert raw_log.stat().st_mode & 0o077 == 0, "Raw compiler output must remain private"
    print("PASS: real failing build keeps escaped and short credentials in private compiler log only")


if __name__ == "__main__":
    main()
