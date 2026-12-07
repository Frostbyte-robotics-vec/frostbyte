# Lokalisierung am Roboter einrichten (D-30)

Das Programm enthält Odometrie (2 Tracking-Räder + IMU, Rückfall auf die Antriebsencoder), GPS-Fusion und Partikelfilter
(Monte Carlo, 4 Distanzsensoren). Ohne eingetragene Werte rechnet es nicht. **Fahren kann dieses Programm noch nicht**: der
Steuer-Task steuert keine Motoren an (A-10, M-10). Geprüft wird durch Schieben von Hand.

Alle Einträge stehen in `config/stacker.hpp` bzw. `config/runner.hpp`. Nichts schätzen: messen oder offen lassen.

## 1. Odometrie (zuerst, ohne GPS und Distanzsensoren)
| Eintrag | Was |
|---|---|
| `port_expect_table`: Antrieb L1…, Antrieb R1… | eine Zeile je Motor, fortlaufend ab 1, höchstens 6 und gleich viele je Seite; negativer Port, wenn der Motor beim Vorwärtsschieben rückwärts zählt. Fehlt in einer Seite ein Port, wird die ganze Seite nicht angelegt (D-31, ADR-061) |
| `port_expect_table`: Track par, Track quer, IMU | Ports (Richtung nicht über das Vorzeichen, sondern unten) |
| `drive_motor` | Getriebeeinsatz (`red_100`, `green_200`, `blue_600`) und `coast`/`brake`/`hold`, z. B. `{.gear = frostbyte::MotorGear::blue_600, .stop = frostbyte::MotorStopMode::coast}` |
| `localization.scale` | Durchmesser Tracking-Rad und Antriebsrad (Zoll), Radumdrehungen je Motorumdrehung, `parallel_sign` (vorwärts positiv), `perpendicular_sign` (nach links positiv), `imu_sign` (gegen den Uhrzeigersinn positiv) |
| `localization.odometry.geometry` | `parallel_y_in` (links positiv), `perpendicular_x_in` (vorn positiv), Versatz vom Drehmittelpunkt |
| `localization.odometry.drive.track_width_in` | Spurbreite |
| `localization_screen` | `true`: Display Zeile 2 zeigt, was fehlt, bzw. die Pose |

Beim Runner stehen Tracking-Geometrie, Raddurchmesser und Spurbreite schon aus dem CAD da; sie sind nicht gemessen (M-14).
`docs/ports.md` immer mit ändern, ein Test vergleicht beides. Ports und Richtungen prüft `port_check_enabled` (F-03, F-09).

## 2. Bauen und flashen
```
git pull
python3 tools/format.py --check
cmake -S test -B build-test && cmake --build build-test && ctest --test-dir build-test
make ROBOT=stacker          # oder runner
pros upload bin/stacker/monolith.bin --target v5 --slot 1 --name stacker     # USB-Kabel am Brain; Runner entsprechend
```
**Immer die Datei nennen.** Ein `pros upload` ohne Datei sucht `bin/monolith.bin`, gebaut wird aber nach `bin/<roboter>/`
(ADR-003): es lädt dann nichts oder einen alten Stand. Auf dem Mac liegt `pros` in der VS-Code-Erweiterung, nicht im PATH:
`~/Library/Application Support/Code/User/globalStorage/sigbots.pros/install/pros-cli-macos/pros` (ebenso der Compiler unter
`…/pros-toolchain-macos/bin`, der für `make` in den PATH muss). Am Brain noch nicht ausprobiert (L-05).

**Mit dem PROS-Knopf** (F-17): einmal die Datei `robot.local.mk` im Wurzelverzeichnis anlegen, Inhalt `ROBOT ?= stacker` (bzw.
`runner`). Dann baut „Build & Upload“ diesen Roboter und lädt ihn hoch. Achtung: immer diesen, auch wenn der andere angeschlossen ist.

## 3. Prüfen
Roboter beim Programmstart etwa 3 s nicht bewegen: das Programm kalibriert die IMU („IMU kalibriert: nicht bewegen“). Die Startpose ist x 0, y 0, Kurs 0 = Feldmitte, Blick in +x-Richtung.
Display Zeile 2:

| Anzeige | Bedeutung |
|---|---|
| `LOC Port fehlt: …` | Port oder `drive_motor` offen |
| `LOC Werte in config/ offen` | ein Maß ist noch NaN oder ein Vorzeichen 0 |
| `LOC wartet auf Sensoren` | IMU kalibriert noch oder ein Gerät antwortet nicht |
| `x … y … h …` | läuft |
| `… RUECKFALL` | ein Tracking-Rad oder die IMU ist ausgefallen, es zählen die Antriebsencoder (Grund im Log) |

Von Hand: 24 in vorwärts schieben → x ≈ 24. Nach links versetzen → y wächst. Gegen den Uhrzeigersinn drehen → h wächst.
Falsches Vorzeichen: den passenden `_sign` umdrehen. Die Pose steht auch im Log auf der SD-Karte. Rest der Prüfung: D-13.

## 4. GPS dazu
`sensors.has_gps = true`, Port „GPS“, `localization.gps.mount` messen. **Offen am echten Gerät:** ob Ursprung, Achsen und
Drehsinn von `pros::Gps` zur Feldkonvention passen (TODO(HW) in `hal/pros/pros_devices.hpp`). Vor dem Vertrauen prüfen:
Roboter an bekannten Stellen, `gx_in`/`gy_in` im Log vergleichen.

## 5. Distanzsensoren und Partikelfilter dazu
Ports „Dist vorn/hinten/links/rechts“, `sensors.distance_count` = Zahl der eingetragenen Ports, `distance.mount` je Sensor
messen, dann erst `mcl.enabled = true`. Vorher klären:
- Startpose: jeder Lauf beginnt bei (0, 0, 0), die Startpose aus der Route fehlt noch (A-12). Den Roboter für den Test in
  die Feldmitte mit Blick in +x stellen, sonst sucht der Filter an der falschen Stelle.
- Feldmaß: `config/field_size.hpp` sagt 144 in (wie `field/field.json`); das echte Feld hat womöglich 140,5 in (SIM-33). Mit
  falschem Maß zieht der Filter die Pose falsch.
- Rechenzeit am Brain ist nicht gemessen: Display Zeile 3 (`cpu max`, `ueberzuege`) beobachten.
- GPS **und** Partikelfilter zusammen waren in der Simulation schlechter als GPS allein (ADR-058): der Filter hilft ohne GPS.
- Der Wand-Reset als Routen-Befehl läuft am Roboter noch nicht (A-10).
