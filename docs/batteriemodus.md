# Sommer- und Winterbetrieb

Das Python-Skript benötigt Python3 und die bereits gehärtete Adapterfirmware.
Es unterstützt die hier beschriebenen MOD-TL3-XH-Parameter. Register anderer
Gerätefamilien dürfen nicht anhand ähnlicher Nummern gleichgesetzt werden.

Die lokale Datei `device-targets.json` enthält beide getrennten Gerätebindungen
nach `examples/device-targets.json`: Adresse, MAC und erwartete sichere Build-ID
für Produktivgerät und getrenntes Ersatzboard. Die Beispiele enthalten nur
Dokumentationsadressen und synthetische Kennungen. Die vorhandene private
Credential-Datei wird über `credentials_file` referenziert; relative Pfade
gelten relativ zum Inventar. Beide Dateien benötigen0600, ihr Verzeichnis0700.
Zusätzlich liegt **neben der Credential-Datei** eine geschützte
`device-identities.json` nach `examples/device-identities.json`. Sie bindet
beide Rollen an unabhängig bestätigte Hardware-MACs. Diese Bindung aus den
bekannten Hardware-/Installationsnachweisen festlegen, nicht automatisch aus
den veränderlichen Zieladressen übernehmen. So werden auch gemeinsam
vertauschte URL-/MAC-Paare vor jedem Netzwerkzugriff abgelehnt. Alle drei
Dateien benötigen 0600 und ihre Verzeichnisse 0700.

Dateien mit echten Einstellungen ausschließlich unter `firmware-private/`
ablegen. Weder diese Dateien noch private Firmwareabbilder veröffentlichen.

Vom Repository-Verzeichnis aus:

```bash
python3 diagnostics/battery_mode.py status --config firmware-private/device-targets.json
python3 diagnostics/battery_mode.py summer --config firmware-private/device-targets.json
python3 diagnostics/battery_mode.py winter --config firmware-private/device-targets.json
```

Diese Befehle lesen nur. Die Modusbefehle zeigen zusätzlich die geplanten
Änderungen. Erst `--apply` löst die explizite Umschaltung aus:

```bash
python3 diagnostics/battery_mode.py summer --config firmware-private/device-targets.json --apply
python3 diagnostics/battery_mode.py winter --config firmware-private/device-targets.json --apply
```

| Modus | Geänderte Einstellungen |
|---|---|
| Sommer | Netzladung aus, Battery-First-Fenster1 aus; normaler Eigenverbrauch |
| Winter | Ladeziel100%, Netzladung erlaubt, Battery First00:00–23:59 |

Beide Modi verlangen eine feste netzbezogene Entladegrenze von **10%**
(Holding3067 für das unterstützte MOD TL3-XH). Status und Vorschau lesen diese
Grenze zuerst und zeigen `minimum_soc_target_percent: 10` sowie den Istwert
`state.minimum_soc_percent` und `state.minimum_soc_policy_met`. Ungültige Registerwerte und Mindest-SOC-Werte außerhalb von 1–100 führen vor jeder Änderung zum Abbruch.
Bei `--apply` wird ein gültiger abweichender Wert einmalig auf10 korrigiert,
bevor Modusparameter geschrieben werden. Schon10 erzeugt keinen erneuten
Auftrag. Alle übrigen Vorbedingungen werden vor dem ersten Write geprüft.
Die Korrektur verlangt sofortiges Rücklesen von 10. Die abschließende
Gesamtprüfung prüft H3067 als letztes Register erneut auf 10. Nach Beginn der Apply-Phase erscheint `state` nur bei vollständig
gültiger Schlussaufnahme; bei Lesefehlern fehlt dieser Schlüssel statt einen
veralteten Vorzustand als aktuellen Zustand auszugeben. Fehler oder spätere Drift
führen zum Abbruch. Vor einer weiteren Änderung muss der Zustand erneut geprüft werden.
Holding3082 wird nicht geschrieben; es kann bei XH die Backup-Box steuern.
Diese Grenze ist weder eine Notstromreserve-Einstellung noch eine Garantie
für einen jederzeit physisch verfügbaren SOC von mindestens10%.

Vor Änderungen prüft das Skript die genaue Geräteidentität und alle neun
XH-Zeitfenster. Andere aktivierte Fenster und eine unbekannte Konfiguration
des ersten Fensters blockieren die Umschaltung. Bereits passende Werte werden
nicht erneut geschrieben. Jeder Schreibauftrag benötigt einen frischen
Einmal-Token und wird zurückgelesen; Register3038/3039 werden zusammen mit
FC16 geschrieben. Bei anderen aktiven
Zeitfenstern meldet die Vorschau `other_schedule_enabled`, bei einem
unbekannten ersten Fenster `unsupported_first_schedule`, jeweils mit einem
festen erklärenden Fehlertext und ohne Schreibauftrag.

Exit0 bestätigt bei `--apply` die gespeicherten Modusparameter und die
zurückgelesene Entladegrenze10%. Er beweist
weder tatsächliches Laden/Entladen noch das Erreichen einer Reserve.
Leistung, SOC und Ersatzstromverhalten müssen getrennt beobachtet werden.
Ohne `--apply` bedeutet Exit0 eine gültige Leseprüfung/Vorschau.

Bei einem Verbindungsabbruch, einem Timeout oder der bekannten Modbus-
Lesefehlermeldung versucht das Skript die Leseoperation insgesamt höchstens
dreimal mit einer Sekunde Abstand. Jeder neue Socket beginnt mit öffentlicher
MAC-Prüfung. Erst danach wird die erwartete Build-ID authentisiert.
Das gemeinsame Budget beträgt 120 Sekunden je CLI-Aufruf. Die verbleibende
Zeit begrenzt die Netzwerk-Timeouts. Authentisierungsfehler, falsche Identität
und ungültige Antworten führen direkt zum Abbruch.

Nach einem exakt bestätigten Schreibbefehl für die Netzladung (H3049) kann
das erste Rücklesen noch den zuvor bestätigten Wert liefern. In diesem Fall
wartet die CLI eine Sekunde und liest H3049 einmal erneut. Der zweite Wert
muss dem Ziel entsprechen. Die Ausgabe zählt diese Abfrage in
`grid_charge_settle_reads`. Der Schritt nutzt das bestehende Zeitbudget.

Das Skript sendet jeden Schreibbefehl höchstens einmal. Geht dessen Antwort
durch einen Verbindungsabbruch verloren, prüft die CLI die betroffenen Werte
mit der begrenzten Lesepolicy. Stimmen alle Werte, setzt sie den Plan fort.
Bei Abweichung oder nicht lesbaren Werten endet der Lauf mit Exit 1. Bereits
ausgeführte Teiländerungen sind möglich. Vor einer neuen Aktion `status` verwenden.

Die JSON-Ausgabe zählt zusätzliche Leseversuche in `read_retries` und geprüfte
Verbindungen in `connections_verified`. `writes_attempted` zählt begonnene
Aktions-POSTs. `writes_confirmed` zählt per Rücklesen bestätigte Schreibschritte.
`writes_reconciled` zählt unter ihnen die Schritte, deren Schreibantwort verloren ging.

Die Geräteprüfung auf derselben Verbindung und HTTP Basic/Einmal-Token
ersetzen keine Transportverschlüsselung. Der Adapter gehört in ein
vertrauenswürdiges Netz; keine Portweiterleitung für Verwaltungsrouten.
