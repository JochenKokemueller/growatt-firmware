# Projektinterne HTTP- und Updatervarianten

Die unveränderten installierten PlatformIO-Pakete bleiben unangetastet.
`GrowattHttp8266` stammt aus `framework-arduinoespressif8266/libraries/ESP8266WebServer`,
`GrowattHttp32` aus `framework-arduinoespressif32/libraries/WebServer` der bereits
gepinnten Projektumgebung. Die SHA256 der ursprünglichen Dateien stehen in
`upstream-sources.json`; die vorhandenen LGPL-Lizenzen sind jeweils beigelegt.

Am 5. Dezember 2026 geändert: Requestparser und zugehörige private Deklarationen
ersetzt; die übrigen APIs/Antwortfunktionen bleiben aus dem jeweiligen Paket.
`platformio.ini` schließt die ursprünglichen Serverbibliotheken aus, damit auch
WiFiManager denselben begrenzten Parser verwendet. Kein Legacy-Parser-Fallback.
`GrowattHttpCommon` enthält die gemeinsamen projektspezifischen Prüfungen.

`SRC/ShineWiFi-ModBus/VerifiedUpdater.cpp/.h` sind eine separat benannte Ableitung
des gepinnten ESP8266-Updaters. Ursprüngliche Hashwerte siehe Manifest, ursprüngliche
Lizenz `VerifiedUpdater.LICENSE`. Geändert: explizites nichtaktivierendes Abort,
Prüfung des letzten Pufferwrites, vollständige BIN-Validierung vor Bootmarkierung
und ausgerichtete Flashlesezugriffe. Der ursprüngliche Updater wird nicht gepatcht.

Die Bibliotheken werden in privaten Builds mitkopiert, zugriffsbeschränkt und
gehasht. Bei einem künftigen SDK-Wechsel müssen API, Parserintegration und
Aktivierungssemantik erneut belegt werden. Eine erfolgreiche Kompilierung oder
ein Host-Flashmodell ist keine Flash-/Funk-/Bootabnahme am Gerät.

Am6. Dezember2026 zusätzlich in beiden Server-Dispatchschleifen korrigiert:
Antwortzustand wird vor dem Parser initialisiert, damit bereits dort gesendete
Uploadablehnungen keine Länge/Chunking-/Antwortheader einer früheren Anfrage erben.
Der am Ersatzboard reproduzierte Fehler wird durch tatsächliche Dispatchkörper
und den tatsächlichen ESP8266-Antwortformatter im Hosttest abgedeckt.

Die öffentlichen Quellen enthalten zusätzlich normalisierte nachgestellte Leerzeichen.
`upstream-sources.json` bezeichnet weiterhin die ursprünglichen Upstream-Dateien,
nicht Prüfsummen der hier angepassten Kopien.
