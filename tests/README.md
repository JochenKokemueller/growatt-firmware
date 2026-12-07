# Prüfungen

Python-Tests verwenden echte lokale HTTP-Server und temporäre Git-Repositories.
C++-Hosttests verwenden Produktionsparser und Modbus-Bibliothek mit emulierter
UART. Keine dieser Prüfungen spricht einen echten Wechselrichter an.

```bash
python3 tests/run_modbus_write_tests.py
python3 tests/run_modbus_write_request_tests.py
python3 tests/run_adapter_trace_tests.py
python3 tests/run_admin_security_tests.py
python3 -m unittest discover -s tests
```

Vollständige Buildmatrix im isolierten Prüfcheckout mit öffentlicher Config:

```bash
cp SRC/ShineWiFi-ModBus/Config.h.example SRC/ShineWiFi-ModBus/Config.h
PLATFORMIO_CORE_DIR="$PWD/.platformio" .venv/bin/pio run -e ShineWifiX -e ShineWifiS -e d1 -e nodemcu-32s -e lolin32 -e UsbTestboard -e Esp12FAdapter
```

Eine bestehende private Config niemals überschreiben. Die drei folgenden
Privacy-Prüfungen erzwingen tatsächliche Compilerfehler und kontrollieren,
dass private Werte nur in geschützten Artefakten bleiben. Sie benötigen eine
eigene `.venv`, `.platformio` sowie installierte Buildabhängigkeiten:

```bash
python3 tests/test_adapter_build_privacy.py
python3 tests/test_portal_build_privacy.py
python3 tests/test_secure_build_privacy.py
```

Gerätetests erfolgen gesondert nach Identitätsprüfung und für Schreib-/
Flashaufträge nach konkreter Freigabe. Ein Hosttest ist keine Geräteabnahme.
Private Gerätezuordnung: [Bedienanleitung](../docs/batteriemodus.md).

```bash
python3 diagnostics/check_admin_device.py --config firmware-private/device-targets.json --profile UsbTestboard
python3 diagnostics/check_normal_runtime.py --config firmware-private/device-targets.json --duration 150
```

Der erste Befehl prüft standardmäßig nur lesende Verwaltungszugriffe und den
Debugport. `--uart-test` löst zusätzlich echte Schreibprüfungen aus, ist nur
mit der konfigurierten UsbTestboard-Bindung zulässig und darf nur am physisch
vom Wechselrichter getrennten Ersatzboard verwendet werden. Die lokale
Zielkonfiguration ersetzt keine Prüfung dieser physischen Trennung.
Zusätzlich zum Paar3038/3039 prüft diese Option H3067:9und11 müssen ohne UART
abgelehnt werden; genau ein FC6-Auftrag mit10 muss am getrennten Board in
E2 enden. Das belegt Dispatch/UART, keine erfolgreiche SOC-Änderung.
Die Hosttests prüfen den exakten FC6-Frame samt CRC und Echo sowie CLI-
Korrekturen von9/20 auf10, fehlerhafte Bestätigungen und spätere Drift.
Der Runtime-Checker beobachtet dieses Ersatzboard mindestens 150 Sekunden
und prüft zusätzlich anfangs und abschließend dessen authentisierte Build-ID.

Fixtures verwenden synthetische MACs und Dokumentationsadressen. Der feste
WiFiManager-AP-Standard ist ein öffentlich bekannter Protokollwert.
Private Gerätedaten und Betriebsnachweise nicht an Issues oder PRs anhängen.
