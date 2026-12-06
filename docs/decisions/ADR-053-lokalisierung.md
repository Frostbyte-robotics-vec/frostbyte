# ADR-053: Lokalisierung als eigene Komponente (Rohwerte → Pose, Rückfall-Token)

Status: angenommen (6. Dez 2026), Ticket D-18. Rat des Advisors (Opus): reine Logik mit einem Rohwert-Struct, Umrechnung aus der
HAL als eigene Funktion, Rückfallgrund als Event-Token statt neuer Spalte (keine neue Log-Version), Token bleibt offen, bis eine
Logzeile es wirklich aufgezeichnet hat; nicht gemessene Werte (NaN) machen die Komponente „nicht bereit“ statt geraten zu rechnen;
die Simulation in D-18 nicht umstellen (würde alle byte-gleichen Logs und Prüfstandszahlen aus D-15/D-17 verschieben), dafür ein
eigenes Folgeticket.

## Kontext
Die Odometrie (TrackingOdometry, DriveOdometry, FallbackOdometry; ADR-012/-015/-018) war fertig und getestet, im Steuer-Task aber
nicht benutzt. D-19 (zweite IMU), D-20 (GPS) und D-21/D-22 (Distanzsensoren) brauchen eine Stelle, an der sie sich einhängen.

## Entscheidung
`lib/estimation/localization.hpp`:
- `LocalizationInputs`: Rohwerte eines Takts in Zoll/Grad mit Gültigkeit je Quelle. Tests brauchen keine Geräte.
- `read_localization_inputs(LocalizationDevices, SensorScale)`: liest `hal::Motor` (je Antriebsseite einer), zwei
  `hal::RotationSensor`, `hal::Imu`; Grad → Zoll über Raddurchmesser (Antrieb zusätzlich Übersetzung), Vorzeichen aus config/.
  Nicht verbunden oder IMU kalibriert → ungültig. Fehlender Zeiger (Port offen) → ungültig, kein Absturz.
- `Localization`: besitzt die `FallbackOdometry`; `reset(pose, inputs)`, `update(inputs)`, `pose()`. Ungültige Antriebsencoder
  halten den letzten Wert (keine NaN in der Odometrie). Übergang in den Rückfall → `pending_event()` = `ODO:FALLBACK:<grund>`,
  bis `clear_event()`.
- `SensorSuite` (imu_count, has_gps, distance_count) je Roboter in config/; `sensors_supported()` lässt per `static_assert` nur zu,
  was umgesetzt ist (heute 1 IMU, kein GPS, keine Distanz). So kann niemand `has_gps = true` setzen, ohne dass etwas passiert.
- `ready()` nur, wenn alle Werte in `config::localization` endlich und sinnvoll sind (Durchmesser/Übersetzung > 0, Vorzeichen ±1,
  Schwellen > 0). In config/ stehen heute NaN bzw. Vorzeichen 0 für alles nicht Gemessene (TODO(HW)); die Schwellen sind die
  Testwerte aus ADR-015/ADR-018 als Startwerte.

- Reset nur mit gültigen, endlichen Rohwerten aller Quellen (`reset()` gibt sonst false zurück). Ein Bezugswert 0 bei noch
  kalibrierendem IMU oder kurz getrenntem Rad wäre im nächsten Takt ein Sprung und damit ein Rückfall für den ganzen Lauf.
- Timeout des Reset-Wunschs (`reset_wait_cycles`, Startwert 200 Takte = 2 s, TODO(HW) gegen die IMU-Kalibrierzeit): Ist eine
  Quelle beim Laufbeginn dauerhaft kaputt, würde ein Warten ohne Ende die Lokalisierung für den ganzen Lauf abschalten – genau
  dafür gibt es aber den Rückfall (ADR-018), und jeder Befehl braucht ein Timeout (CLAUDE.md). Nach Ablauf genügen gültige
  Antriebsencoder: Start mit neutralen Bezugswerten für die ungültigen Quellen, das sofort folgende update() mit denselben Flags
  löst den Rückfall mit Token aus (`ODO:FALLBACK:IMU` bzw. `…_INVALID`). Ohne gültige Encoder wird weiter gewartet (darunter gibt
  es keinen Rückfall). Rat des Advisors (Opus) beim Review vor dem PR.
- Jeder Lauf beginnt neu: Laut ADR-047 ist jede Phase (Autonomie, Fahrer) ein eigener Lauf mit eigener Log-Datei. Der Steuer-Task
  ruft beim Eintritt in Autonomie oder Fahrer `request_reset(pose)`; `update()` erfüllt den Wunsch im ersten Takt mit gültigen
  Rohwerten. Pose, Rückfall und ein noch offenes Token des alten Laufs entfallen (das Token gehört nicht in die neue Datei).
  Rat des Advisors (Opus) bei der Prüfung vor /finish: sonst übernähme ein Fahrerlauf Pose und Rückfall aus der Autonomie, ohne
  dass `ODO:FALLBACK` in seiner Datei steht.
- `record_with_localization(log, rec, loc)`: trägt die Pose ein, hängt das Token an (`LogRecord::append_event`, mit `;`) und
  löscht es nur, wenn `record()` die Zeile angenommen hat. Liegt in lib/, damit es getestet ist (scheiterndes `record()`).

`src/main.cpp`: Der Steuer-Task rechnet nur, wenn `ready()` und alle Geräte da sind (`LocalizationDevices::complete()`; die Geräte
legt D-13 an). Startpose heute (0, 0, 0) (TODO(A-12): Startpose der gewählten Route).

## Folgen
- Neue Event-Token sind laut docs/log_format.md keine Formatänderung; die Liste dort ist ergänzt.
- Die Simulation rechnet weiter ihre eigene vereinfachte Odometrie (Weg + IMU). Dass sie dieselbe Komponente benutzt, ist ein
  eigenes Ticket (D-25); D-19 bis D-22 setzen das für ihre Sim-Kriterien voraus.
- Mit echten Werten (M-14, D-13, F-09) wird `ready()` wahr; bis dahin bleiben die Pose-Spalten am Roboter leer.
- Geprüft auf dem Laptop (Fake-HAL); der ARM-Build läuft in der CI.

## Nachtrag D-25 (2026-12-06): Simulation rechnet die Pose mit Localization
Rat des Advisors (Opus) vor dem Schreiben: Referenz vor der ersten Codezeile; Rauschen der Tracking-Räder aus `sensoren.tracking`
(dorthin schreibt D-23 die Messwerte), eigener Block für die Antriebsencoder; config/-Werte nur ersetzen, wo nicht endlich;
kein zweiter Fusionspfad; Gegenprobe Vorzeichen; Fehlalarme zählen, Schwellen nicht anpassen.
- **Schalter** `roboter.<name>.sensoren.lokalisierung.aktiv` (Standard **false**; fehlt der Block: aus). `tools/bench.py
  --lokalisierung` schaltet in einer Kopie ein (wie `--fehler`). Aus = byte-gleich: 163 CSV-Dateien (20 Skills-Läufe,
  `--demo --seed 1`, `bench.py --runs 3`) ab Zeile 2 identisch zur Referenz vor D-25.
- **Sensormodelle** (`sim/localization_sim.*`): Parallel- und Querrad aus der wahren Bewegung im Roboter-System mit Hebelarm
  (Parallelrad −θ·y, Querrad +θ·x, wie TrackingOdometry), Rauschen/Skalierung aus `sensoren.tracking`; Antriebsencoder aus
  dem Weg der Antriebsseiten (`links_in`/`rechts_in`, mit Schlupf), Rauschen aus `lokalisierung.antriebsencoder`; eigene
  Zufallsströme (4–7). Ausfall-Szenario `lokalisierung.ausfall {sensor: parallel|quer|imu|antrieb, ab_s}`.
- **Werte**: `Localization` bekommt `config::<roboter>::localization` (Schwellen, Fusion wie am Roboter). Nicht endliche Felder
  (Stacker-Geometrie, Spurbreite: TODO(HW)) ersetzt die Simulation durch ihre Modellwerte, die Software kennt die Einbaulage
  dann genau; endliche Werte aus config/ bleiben (Runner: CAD). Umrechnung neutral (die Simulation liefert Zoll), GPS-Einbaulage
  0 (Sim-GPS misst am Drehmittelpunkt), GPS an wie `fusion.aktiv`. Mit Schalter an laufen der alte Wegmesser und der alte
  Fusionspfad nicht; das IMU wird einmal je Takt gemessen. Token wie am Roboter: erst `ODO:FALLBACK`, dann `GPS:`.
- **Messung** (Schalter an, Seeds 1–20, realistic; neue Zahlen, nicht mit D-15/D-17 vergleichen):
  - Skills, Median Odometriefehler max. (in): Stacker 3,10 → **0,64**, Runner 0,69 → **1,94**; am Ende je etwa 0,09.
    Punkte (Teamsumme) Median 81 → 81, P10 70,5 → 66. `ODO:FALLBACK`: **0** in 40 Logs.
  - Prüfstand (`bench.py --runs 20 --lokalisierung`): Stacker gleich oder besser (Schätzfehler square_48x5 0,32 → 0,24 cm);
    Runner auf langen Geraden schlechter (straight_48 Schätzfehler 0,26 → 0,58 cm, bestanden 100 → 95 %; straight_79 100 → 80 %).
  - Ausfall-Szenario (Parallelrad ab 20 s, 20 Skills-Läufe): genau ein `ODO:FALLBACK:PARALLEL_INVALID` je Log (40/40),
    Punkte unverändert (Median 81, P10 66), Odometriefehler max. Stacker 0,97 in, Runner 1,38 in (im Rückfall weniger als im
    Normalbetrieb, weil die Verdachtstakte unten entfallen).
- **Befund (→ D-26)**: Der Mehrfehler des Runners kommt aus den Verdachtstakten der FallbackOdometry
  (`DriveOdometry::imu_suspect`): Bei schneller Geradeausfahrt täuschen Seitenungleichheit und Rauschen der Antriebsencoder
  eine Drehung vor, der Takt rechnet mit dem Encoder-Kurs, der Kurs wandert still (kein Token). Gegenprobe: Encoder ohne
  Fehler → Runner 0,71 in; nur Skalierung 2 % → 0,88, nur Rauschen → 0,86, beides → 1,94. Die Schwellen in config/ bleiben
  (Software-Entscheidung); die Encoder-Werte sind Schätzungen (D-24 misst sie).
- **Entscheidung über den Standard: bleibt aus.** Gründe: Stacker-Geometrie und Antriebsencoder sind nur geschätzt, der Befund
  aus D-26 ist offen, und die Zahlen aus SIM-44/46 und den Prüfständen beruhen auf dem alten Modell. Einschalten, wenn D-24
  echte Werte geliefert und D-26 die Verdachtstakte geklärt hat; dann D-19/D-21/D-22 mit Schalter an.
- **Nachtrag D-26 (2026-12-06)**: Der Befund ist behoben (`suspect_min_cycles = 3`, ADR-018-Nachtrag D-26): Runner Skills
  Odometriefehler max. Median 1,94 → 0,69 in. Der Schalter bleibt aus, bis D-24 echte Werte geliefert hat.
