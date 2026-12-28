# Growatt-Firmware

Firmware für Growatt-ShineWiFi-S/-X und eigene ESP8266-/ESP32-Adapter,
mit numerischen Modbus-Leseantworten und geschützter lokaler Verwaltung.
Grundlage ist [OpenInverterGateway](https://github.com/OpenInverterGateway/OpenInverterGateway),
ursprünglich Growatt_ShineWiFi von otti. Herkunft und Lizenzen bleiben in
`LICENSE` und [lib/README.md](lib/README.md) erhalten.

Dieser Branch veröffentlicht eine eigenständig weiterentwickelte, geprüfte
Firmwarefamilie. Er ist kein vollständiger Abgleich mit dem aktuellen
Funktionsumfang des Upstreams; die unterstützten Profile stehen unten.

## Bauen und konfigurieren

```bash
python3 -m venv .venv
.venv/bin/pip install platformio
cp SRC/ShineWiFi-ModBus/Config.h.example SRC/ShineWiFi-ModBus/Config.h
PLATFORMIO_CORE_DIR="$PWD/.platformio" .venv/bin/pio run
```

Vor einem privaten Build `Config.h` lokal anpassen und schützen. Die Datei ist
ignoriert und gehört nie ins Repository. Auch WLAN-/MQTT-Hostnamen,
Gerätekennungen und Firmware mit eingebauten Geheimnissen bleiben lokal.
Die MQTT-Fallbackadresse ist nur ein Dokumentationsplatzhalter; den echten
Broker lokal konfigurieren. Eine bestehende private Config nicht überschreiben.

Buildprofile: `ShineWifiX`, `ShineWifiS`, `d1`, `nodemcu-32s`, `lolin32`,
`UsbTestboard`, `Esp12FAdapter`. Hardware und Verdrahtung vor einem Flash prüfen.
Die beiden ESP-12F-Profile deaktivieren den A0-Taster; die Standard-Shine-Profile
bleiben erhalten. Ein Build beweist keine Gerätekompatibilität und flasht nicht.

## Zugriffsschutz

Verwaltungs-, Diagnose-, Schreib- und Updateaktionen benötigen individuelle
Admin-Zugangsdaten; Änderungen zusätzlich einen Einmal-CSRF-Token. Die
öffentliche Beispielkonfiguration aktiviert keine Verwaltung mit schwachen
Beispielpasswörtern. Debuglistener sind in sicheren Auslieferungen deaktiviert.
Die Profile `UsbTestboard` und `Esp12FAdapter` begrenzen Schreibregister auf
unterstützte Ladeaktionen. Die übrigen Profile behalten die generische
Modbus-Verwaltung für ihre jeweiligen Gerätefamilien.

Ein privater sicherer Build verwendet `diagnostics/build_secure_adapter.py`
und eine geschützte JSON-Credential-Datei mit den Profilen `UsbTestboard` und
`Esp12FAdapter`. Jedes hat `username`, `password`, `ap_password`; alle vier
Passwörter müssen verschieden und 32–63 URL-sichere ASCII-Zeichen lang sein.
Datei 0600, Verzeichnis 0700. Keine Passwörter als Kommandozeilenargumente.
Private Quellen, Compilerlogs und Images nur unter `firmware-private/` oder
`.pio/` ablegen. Die konkreten Builderoptionen zeigt `--help`.

HTTP-Authentisierung und CSRF verhindern kein Mitschneiden oder Manipulieren
im Netz. Der Adapter gehört in ein vertrauenswürdiges lokales Netz;
Verwaltungsrouten nicht per Portweiterleitung ins Internet stellen.

## Batterie und Diagnose

[Sommer-/Winter-Skript und private Gerätezuordnung](docs/batteriemodus.md):

```bash
python3 diagnostics/battery_mode.py status --config firmware-private/device-targets.json
python3 diagnostics/battery_mode.py summer --config firmware-private/device-targets.json
python3 diagnostics/battery_mode.py winter --config firmware-private/device-targets.json
```

Die Geräteidentitäten sind zusätzlich unabhängig in `device-identities.json`
neben der Credential-Datei gebunden; siehe Bedienanleitung.

Ohne `--apply` ausschließlich Status/Vorschau. Sommer bedeutet Eigenverbrauch
und Netzladung aus; Winter Ladeziel 100 % und ganztägig Battery First mit
Netzladung. Beide Modi verlangen eine feste Entladegrenze von10% an H3067;
`--apply` korrigiert gültige Abweichungen einmalig vor den Modusaktionen und
prüft den Wert sofort und abschließend. Die CLI toleriert vorübergehende
Lesefehler mit höchstens drei Versuchen und sendet jeden Schreibauftrag
höchstens einmal. Die Umschaltung erfolgt per ausdrücklichem Aufruf.

Die Modbus-Leseschnittstelle `/postQueryModbus` bleibt für NAS-Anwendungen
ohne Admin-Geheimnis numerisch nutzbar. Halte- und Eingangsregister sind getrennte
Tabellen. Gespeicherte Parameter beweisen keine tatsächliche Ladeleistung.

[Testanleitung](tests/README.md) und
[bereinigte Veröffentlichung](docs/veroeffentlichung.md).
Geräteprotokolle, Seriennummern und private Buildartefakte sind kein Bestandteil
dieser öffentlichen Quellen.
