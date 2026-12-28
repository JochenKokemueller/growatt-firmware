# Prüfungen

Python-Tests verwenden echte lokale HTTP-Server und temporäre Git-Repositories.
C++-Hosttests verwenden Produktionsparser und Modbus-Bibliothek mit emulierter
UART. Keine dieser Prüfungen spricht einen echten Wechselrichter an.

```bash
python3 tests/run_modbus_write_tests.py
python3 tests/run_modbus_write_request_tests.py
python3 tests/run_adapter_trace_tests.py
python3 tests/run_adapter_uart_tests.py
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
mkdir -p .build-logs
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

## UART-Mitschnitt in Diagnosebuilds

ESP8266-Builds mit `ADAPTER_DIAGNOSTICS=1` bieten zusätzlich den geschützten
GET-Endpunkt `/__adapter_uart_diag`. Vor einem privaten Abruf wie bei allen
Adminzugriffen öffentliche MAC und authentisierte Build-ID auf derselben
Verbindung gegen das unabhängige Rolleninventar prüfen. Abruf ist rein lesend,
führt keinen Modbusauftrag aus und benötigt keinen Aktionstoken.

Schema1 enthält `last_read` und `failed_read` (vor der ersten entsprechenden
Transaktion jeweils `null`). Spätere Erfolge erhalten die letzte Fehlaufnahme;
ein neuer Fehler ersetzt sie. Nur FC3/FC4 werden aufgenommen, Schreibframes
nicht. Keine UART-Ausgabe oder zusätzliche Empfangslesung, keine geänderten
Timeouts oder Wiederholungen. Boot verwirft den flüchtigen Mitschnitt.

Je Transaktion: TX16/RX256/Drain32 gespeicherte Bytes. `hex`, `used`, `total`,
`truncated` und `count_saturated` machen Begrenzung sichtbar. `drained` sind die
vor dem ersten angenommenen TX-Byte gelesenen alten Empfangsbytes. RX-Zeiten
sind Millisekunden seit Transaktionsbeginn, ohne RX `null`; uint32-Zeitdifferenzen
berücksichtigen den Millisüberlauf. Fehlerbits:1=UART-Overrun,2=RX-Error;
`errors_before` sind alte Sticky-Flags, `errors_after` die seit der Anfangsprobe
beobachteten Flags. Die Abfragen löschen die Hardwareflags. Bei unbekannter
Hardwarebindung ist `errors_available=false`, nicht „UART fehlerfrei“.

Mitschnitt und zwei HTTP-Aufnahmekopien zusammen bleiben unter2560Bytes.
Beobachtung kostet etwas Laufzeit; ein Hosttest belegt keine elektrische
Störungsfreiheit oder erfolgreiche Geräteabnahme. Echte Mitschnitte enthalten
private Geräteidentität und Betriebsdaten und bleiben ausschließlich lokal
unter einem ignorierten Verzeichnis mit0700/0600. Niemals an GitHub anhängen.

Für die Saison-CLI prüfen `test_battery_mode.py` und `test_battery_transport.py`
die Grenzen für Leseversuche, die Identitätsprüfung nach Verbindungsabbruch
und die Rücklesebestätigung nach verlorener Schreibantwort. Die Tests laufen
am lokalen HTTP-Server beziehungsweise mit kontrollierter Uhr.
