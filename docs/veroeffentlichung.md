# Bereinigte Veröffentlichung

Interne Entwicklungsstände können Konfigurationen und Betriebsnachweise auch
in früheren Commits enthalten. Ein Löschen im letzten Commit genügt nicht.

`tools/prepare_publication.py` exportiert ausgewählte committete Dateien
in einen sauberen, unabhängigen Klon des öffentlichen Upstreams. Beide
Repositories müssen sauber sein. Die Git-Objektdatenbank wird nicht kopiert.
Der Export entfernt nicht ausgewählte versionierte Dateien im Ziel; dieses
Ziel muss deshalb ein eigens angelegter Veröffentlichungsklon sein.

```bash
python3 tools/prepare_publication.py export --source SOURCE --destination PUBLIC_CLONE
```

Die feste Dateiliste steht in `tools/publication-files.json`; neue Dateien
werden erst nach ausdrücklicher Aufnahme und Prüfung veröffentlicht. Ganze
Verzeichnisse sind keine Freigabe. Übernommen werden Produktquellen,
Bibliotheken samt Lizenzen, Diagnoseprogramme,
Tests, Buildkonfiguration und ausgewählte allgemeine Anleitungen. Keine
internen Übergaben, Arbeitsregeln, Konfigurationen, Archive, Fotos,
Compilerlogs oder privaten Images. Symlinks und binäre Quelldateien ablehnen.
Die automatisch laufenden bisherigen Workflows sind nicht Teil der Auswahl;
Prüfungen vor Veröffentlichung lokal ausführen.

Nach Sichtprüfung Änderungen im Ziel committen. Eine private Audit-Datei
enthält `{"values": ["REPLACE_WITH_PRIVATE_AUDIT_VALUES"]}` und ausschließlich
lokal bekannte Geheimnisse, zusammengesetzte Basic-Auth-Werte, SSIDs,
Hostnamen, Seriennummern und andere auszuschließende Kennungen. Keine
kurzen allgemeinen Wörter eintragen. Datei 0600 und Verzeichnis 0700.

```bash
python3 tools/prepare_publication.py audit --repo PUBLIC_CLONE --base PUBLIC_BASE_SHA --values-file PRIVATE_FILE
```

Geprüft werden der aktuelle Baum sowie alle ausgehenden Blob-/Commitdaten,
Dateinamen und Metadaten relativ zur öffentlichen Basis. Jeder ausgehende
Commit-Baum wird vollständig auf Dateinamen und Modi geprüft, auch wenn
mehrere Namen denselben bereits bekannten Blob verwenden. Bekannte private
Werte auch in üblichen JSON-/Escape-/URL-/Base64-Codierungen, RFC1918-Adressen,
nicht synthetische MACs und lokale Benutzerpfade werden erkannt. Ausnahmen:
der öffentliche feste AP-Standard, standardisierte RFC1918-Bereichsdefinitionen
mit Präfixlänge, Loopback und Dokumentationsadressen sowie
synthetische MACs mit Präfix 02:00:00. Befunde nennen Kategorien und Hashes,
keine privaten Fundtexte. Exit 0 bedeutet keine Funde mit diesen Prüfregeln;
es ist keine Garantie für unbekannte Geheimnisse oder beliebige Codierungen.

Zusätzlich gesamten Dateibaum und ausgehenden Diff manuell prüfen, die privaten
Audit-Werte vollständig halten und das vollständige Test-/Buildgate auf dem
tatsächlichen Veröffentlichungsstand ausführen. Keine privaten Buildartefakte
in Releases oder Actions hochladen. Nur den geprüften Branch pushen, keine
internen Tags/Branches, kein Mirror- oder Force-Push. Den Remote-Commit nach
dem Push zurückprüfen.
