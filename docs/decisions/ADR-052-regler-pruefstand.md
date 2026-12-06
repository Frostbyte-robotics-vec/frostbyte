# ADR-052: Regler-Prüfstand in der Simulation (Bench)

Status: angenommen (30. Nov 2026), Ticket SIM-49. Folgetickets: SIM-50, SIM-51, SIM-52, D-15.

## Kontext
Ziel des Teams: die Skills-Matches vollständig autonom fahren. Dafür muss jede Einzelbewegung (geradeaus, drehen,
schräg anfahren) klein und vorhersagbar im Fehler sein. Bisher gibt es nur die Antriebs-Prüfung D-07
(`tools/drive_check.py`: ein Lauf, eine Zahl, 2 cm / 2°). Um Regler (PID-Werte, später Vorsteuerung und Profile) zu
vergleichen, fehlt ein wiederholbarer Prüfstand mit vielen Seeds, mehreren Standard-Manövern und getrennten
Fehlerquellen.

## Entscheidung
- `tools/bench.py` ist der Prüfstand. Er erzeugt je Szenario eine Route (`start pose` + `goto pose` bzw. `turn` +
  `end hold`) und ein leeres Feld (nur `START_STACKER`/`START_RUNNER`, keine Goals/Objekte, wie
  `test/fixtures/field_drive.json`), ruft das vorhandene `frostbyte_sim` mit `--runs/--seed/--noise/--params` und wertet
  die Logs v1 aus. Kein neues C++-Programm, kein neues Dateiformat: Szenarien stehen als Liste in `tools/bench.py`.
  Der jeweils andere Roboter steht mit `test/fixtures/empty.route` in einer Ecke.
- Ende einer Bewegung = erste Logzeile, in der `route_step` den Bewegungsschritt verlässt (Controller meldet done,
  timeout oder blocked). Gemessen wird dort und zusätzlich **in Ruhe** 0,5 s später (der Controller gibt nach done
  0 V, der Roboter rollt aus). Bestanden richtet sich nach dem Fehler in Ruhe, denn der zählt am Feld.
- Szenario-Art `chain` (z. B. `square_48x5`, 20 Fahrten ≈ 50 s): misst, wie der Schätzfehler über viele Bewegungen
  wächst; Werte an der letzten Ecke, dazu das Maximum über alle Ecken.
- Drei Fehler, immer getrennt ausgewiesen:
  - **gesamt** = wahre Pose − Ziel (das, was auf dem Feld zählt),
  - **Regelung** = geschätzte Pose − Ziel (was der Regler sieht und verantwortet),
  - **Schätzung** = wahre Pose − geschätzte Pose (Odometrie/IMU/GPS, kein Reglerthema).
  Ein Regler darf nie darauf getunt werden, Schätzfehler zu verdecken.
- Weitere Kennzahlen je Lauf: Dauer, Überschwingen (in Fahrtrichtung bzw. Drehrichtung), größter Querversatz
  (Geradeausfahrt), Richtungsfehler am Ende einer Fahrt, Positionsverschiebung beim Drehen, Timeout/Blocked.
- Zusammenfassung je Szenario: Mittelwert, P95, Maximum und Anteil bestanden (Grenzen wie D-07: 2 cm, 2°; per Option
  änderbar). Ausgabe: `bench.csv` (eine Zeile je Lauf) und `bench.md` (Tabelle) im Ausgabeordner.
- Der Prüfstand **reiht Regler**; er sagt keine absoluten Fehler am echten Roboter voraus, solange die Fahrwerte in
  `sim/sim_params.json` Schätzungen sind (SIM-08). Darum prüft SIM-51 die Reihenfolge über gestreute Modellwerte.
- Neue Regler (Vorsteuerung, Profile, D-15) kommen nach `lib/control/`, nicht nach `sim/`, damit der Roboter denselben
  Code fährt. Neue Physik (SIM-50) kommt in `sim/drive.*` mit Werten in `sim/sim_params.json`, standardmäßig aus, damit
  bestehende Logs byte-gleich bleiben.

## Verworfen
- Eigenes C++-Bench-Programm mit eigener Schleife um `DriveModel`: hätte Odometrie, Sensormodelle und Routenlogik doppelt
  und könnte von `run_match` abweichen. Ein Lauf von `frostbyte_sim` dauert ~0,15 s, das reicht für Hunderte Läufe.
- Messung bei Matchende: nach `end hold` rollt der Roboter aus bzw. die Odometrie driftet weiter; das misst nicht die
  Bewegung.

## Nachtrag SIM-52 (30. Nov 2026): Reglerwerte zur Laufzeit und Gain-Sweep
- `frostbyte_sim --gains <datei.json>` ersetzt einzelne Felder der Regler aus `config/<roboter>.hpp`, **nur in der
  Simulation** (`sim/gains.hpp`). Aufbau `{"stacker"|"runner": {"lateral"|"angular": {PidGains-Felder},
  "motion": {MotionConfig-Felder}}}`, Feldnamen wie im C++-Code, Schlüssel mit `_` sind Kommentare. Unbekannte
  Schlüssel, Nicht-Zahlen, negative oder nicht endliche Werte → Fehler mit Pfad (z. B. `runner.lateral.kq`), nichts
  wird still ignoriert; bei einem Fehler bleibt alles unverändert. Ohne `--gains` sind die Logs byte-gleich
  (`test/cli_gains.cmake`).
- Warum JSON und dieselben Namen: der JSON-Leser der Simulation ist schon da (ADR-007), und die Namen entsprechen
  `PidGains`/`MotionConfig` bzw. dem Tuning-Modus (ADR-020). Ein Ergebnis lässt sich so 1:1 nach config/ übertragen.
- `tools/bench.py --gains` und `--sweep "roboter.block.feld=w1,w2;…"` (kartesisches Produkt). Rangfolge: Anteil
  bestanden ↓, schlechtestes P95 in Ruhe / Grenze ↑, mittlere Dauer ↑; dazu bestanden je Szenario. Der Sweep schlägt
  Werte vor, er ändert config/ nie selbst. Ein Raster wächst multiplikativ: der Aufruf nennt die Zahl der Simulationen.
- Verworfen: Werte über Umgebungsvariablen oder sim_params.json. Reglerwerte sind keine Modellwerte (CLAUDE.md:
  sim_params.json nur für Modellzahlen), und Umgebungsvariablen sind im Log nicht nachvollziehbar.

## Nachtrag SIM-51 (30. Nov 2026): Robustheit über gestreute Fahrwerte
- `tools/bench.py --perturb N [--perturb-seed S] [--perturb-range …]`: neben „nominal“ N Varianten von
  sim_params.json; je Roboter eigener Zug (Python `random.Random(S)`, feste Reihenfolge → reproduzierbar).
  Standardbereiche: kS ±30 %, kV ±15 %, kA ±30 %, Spurbreite ±5 %, mu ±20 % (relativ), Akku 11,5–12,8 V (absolut).
  Die Bereiche sind eine Analyse-Einstellung des Prüfstands, keine Modellzahl; Nennwerte bleiben nur in sim_params.json.
  Varianten liegen als Dateien in `<out>/varianten/` (nachvollziehbar, `--params`-fähig).
- Bericht: „bestanden“ über alle Varianten zusammen, dazu die schlechteste Variante je Szenario und die Liste der
  gezogenen Faktoren. Sweep: Rang zuerst nach „bestanden in der schlechtesten Variante“ (Mittel über die Szenarien je
  Variante, davon das Minimum), dann bestanden, P95/Grenze, Dauer. Ohne `--perturb` ist das dieselbe Rangfolge wie vorher.
- Warum das Minimum über Varianten: die Nennwerte sind geschätzt (SIM-08); ein Regler soll in jeder plausiblen
  Variante tragen, nicht nur im Mittel.
