# ADR-018: Stacker-Odometrie mit Rückfall bei Ausfall eines Tracking-Rads

Status: angenommen (2. Nov 2026), Ticket D-08. Hinweis (F-14): Die Klasse heißt im Code `FallbackOdometry` (`lib/estimation/fallback_odometry.hpp`), weil sie auch für den Runner gilt; die Entscheidung unten gilt unverändert. Der Advisor (Opus) hat vorgegeben: eine aktive Pose, die andere Odometrie wird jeden Takt darauf gesetzt (kein Posensprung per Konstruktion); erst prüfen, dann integrieren, auch in der Wartezeit des Stillstands; `DriveOdometry` nicht per `reset()` angleichen (würde den IMU-Befund löschen); IMU nicht ungeprüft in `TrackingOdometry`.

## Entscheidung
- `lib/estimation/stacker_odometry.hpp`, Klasse `StackerOdometry`, enthält `TrackingOdometry` (D-02) und `DriveOdometry` (ADR-015). Eingabe: Summen links/rechts, Parallel- und Querrad je mit Gültig-Flag, IMU-Heading mit Gültig-Flag.
- Die Klasse besitzt die aktive Pose. Jeden Takt rechnet die Schatten-`DriveOdometry` von der aktiven Pose aus (ihre Drehung dieses Takts ist der Erwartungswert), danach wird entschieden, wer die Pose liefert; die andere wird auf sie gesetzt (`DriveOdometry::set_pose`, neu, ändert nur die Pose; `TrackingOdometry::reset` mit den aktuellen Rohwerten).
- Erwartungswert je Takt aus den Antriebsencodern und der Drehung der Schattenodometrie (IMU oder Encoder):
  - Parallelrad: `(Δlinks + Δrechts)/2 − Δθ · parallel_y_in`
  - Querrad: `Δθ · perpendicular_x_in` (der Antrieb hat keine Seitenbewegung)
- Ausfallarten je Rad: **ungültig** (HAL-Flag oder nicht endlich) und **Sprung** (|Messung − Erwartung| > `jump_in` in einem Takt) schalten sofort um; **Stillstand** (|Erwartung| > `still_drive_in`, Messung < `still_wheel_in`) nach `still_cycles` Takten in Folge. Zusätzlich IMU-Ausfall: sobald die Schattenodometrie `degraded()` ist, gilt der Rückfall (Grund `imu`), damit kein NaN-Heading in die Tracking-Pose gelangt.
- Der Takt, der den Ausfall zeigt, und alle Verdachtstakte (Stillstandszähler > 0, `DriveOdometry::imu_suspect()`) werden mit den Antriebsencodern gerechnet; danach wird die Tracking-Seite wieder angeschlossen. Sonst bliebe die Pose um `still_cycles` × Weg je Takt zurück.
- Der Rückfall ist endgültig bis `reset()`. `degraded()` und `fallback_reason()` (`StackerFallback`) wie in ADR-015. Verdrahtung in Safe-Modus, Log und Controller-Warnung gehört nicht zu D-08.
- Schwellen kommen über den Konstruktor; echte Werte später in `config/` (TODO(HW)). Tests nehmen eigene Werte.

## Schwellen im Test (Messwerte, Sim mit 5 % Skalierungsfehler, Rauschen, Drift, 15 % Antriebsschlupf im Anlauf)
- Größte Abweichung vom Erwartungswert in einem Takt: Parallelrad 0,42 in, Querrad 0,06 in; `jump_in` im Test 1,0 in (Faktor ≈ 2,4 Reserve zum Parallelrad). Die echten Werte am Roboter messen (TODO(HW)).
- Querrad eingefroren bei schneller Drehung: Positionsfehler bis 0,64 in durch den unentdeckten Anlauf.
- Der Sprung beim Umschalten selbst ist < 0,05 in / < 0,1° (Test misst den Fehlersprung genau im Umschalttakt).

## Grenzen
- Querrad: Die Antriebsencoder liefern keine Seitenreferenz. Ein eingefrorenes Querrad ist nur bei Drehung mit `perpendicular_x_in ≠ 0` sichtbar und nur, wenn der Erwartungswert über `still_drive_in` liegt (im Anlauf einer Drehung nicht); bei Geradeausfahrt liest es ohnehin ≈ 0 und ist harmlos. Je Takt geht höchstens `still_drive_in` als Fehler ein.
- Schiebt ein Gegner den Roboter seitlich oder rutscht er, kann das Querrad mehr als `jump_in` messen: falscher Alarm → Rückfall (sicher, aber ungenauer). Ebenso drehende Antriebsräder gegen eine Wand (Parallelrad steht, Encoder drehen). `jump_in` und `still_cycles` am Roboter so wählen, dass Schlupf darunter bleibt.
- Rückfall rechnet ohne Querrad (`dy = 0`) und mit Antriebsencodern: ungenauer als Tracking, aber stabil.
- Ausfall der Antriebsencoder selbst wird nicht geprüft.

## Nachtrag (D-11, 2026-11-07): Klasse für beide Roboter, umbenannt
Der Runner bekommt zwei Tracking-Räder (CAD-01) und nutzt dieselbe Odometrie wie der Stacker. Die Klasse heißt deshalb nicht mehr `StackerOdometry`, sondern `FallbackOdometry` (`lib/estimation/fallback_odometry.hpp`); der Ausfallgrund `StackerFallback` heißt `TrackedFallbackReason` (`FallbackReason` ist durch ADR-015 belegt). Rat des Advisors (Opus): umbenennen, solange noch keine Verdrahtung in `src/` existiert und kein offener Branch die Klasse nutzt (geprüft); einen Namen wählen, der nicht mit `TrackingOdometry` verwechselbar ist; kein Alias. Verhalten und Schwellen unverändert; die Tests laufen jetzt für zwei Geometrien (Querrad hinter bzw. vor der Drehmitte).

## Nachtrag (D-26, 2026-12-06): IMU-Verdacht wirkt erst ab 3 Takten in Folge, Drehung wird nachgeholt
**Befund (aus D-25, hier nachgemessen).** Mit `lokalisierung.aktiv` schlägt `DriveOdometry` bei schneller Geradeausfahrt
einzelne Takte lang an („IMU steht, Encoder drehen“): Seitenungleichheit und Rauschen der Antriebsencoder täuschen mehr als
`still_encoder_deg` Drehung vor. Jeder solche Takt rechnete bisher mit der Encoder-Drehung; die Fehler haben wegen der
Seitenungleichheit ein festes Vorzeichen und summieren sich. Gemessen (20 Skills-Läufe, realistic, Schalter an):

| | Verdachtstakte Runner (Anteil, Median / Max) | Runner Pos.-Fehler max. (Median / Max, in) | Runner Kursfehler max. (Median / Max, °) | Stacker Pos.-Fehler | Stacker Kursfehler |
| --- | --- | --- | --- | --- | --- |
| vorher, Seeds 1–20 | 0,32 % / 0,58 % | 1,94 / 4,48 | 3,48 / 6,75 | 0,64 / 1,40 | 1,30 / 2,96 |
| nachher, Seeds 1–20 | 0,32 % / 0,53 % | 0,69 / 0,87 | 1,10 / 1,22 | 0,58 / 0,71 | 1,12 / 1,26 |
| vorher, Seeds 101–120 | 0,35 % / 0,53 % | 1,76 / 6,74 | 2,99 / 6,49 | 0,56 / 1,17 | 1,14 / 2,52 |
| nachher, Seeds 101–120 | 0,32 % / 0,48 % | 0,72 / 0,88 | 1,13 / 1,21 | 0,58 / 0,76 | 1,08 / 1,22 |

Stacker-Verdachtstakte: Median 0,08 % (Max 0,17 %). Es reichen also etwa 20 Takte je Minute für mehrere Grad Kursfehler.
`ODO:FALLBACK` in allen Läufen 0; Punkte unverändert (Median gleich, schlechtester Lauf Seeds 1–20 besser).

**Entscheidung** (mit Advisor, Opus): neuer Wert `DriveOdometryParams::suspect_min_cycles`. Der Verdacht wird erst wirksam,
wenn er so viele Takte in Folge besteht; davor zählt weiter das IMU. Beim Wirksamwerden wird die bis dahin aufgelaufene
Drehung (Encoder minus IMU) in einem Schritt nachgeholt, danach rechnet jeder Takt wie bisher mit den Encodern, bis das IMU
wieder mitdreht oder nach `still_cycles` der Ausfall bestätigt ist. Endet eine noch nicht wirksame Folge durch einen Sprung
oder eine ungültige Messung, wird ebenfalls nachgeholt (das IMU stand dann schon); löst sie sich normal, wird nichts
nachgeholt. `imu_suspect()` meldet nur noch den wirksamen Verdacht (`FallbackOdometry` nimmt erst dann die Antriebsencoder).
- Wert in `config/stacker.hpp` und `config/runner.hpp`: **3**. Kleinster Wert, der die Drift auf beiden Seed-Bereichen
  beseitigt (2: Runner max. 1,15 in / 1,59°; 3, 5, 20: gleich, 0,87 in / 1,22°). Standard im Struct ist 1 (Verhalten vor
  D-26), damit bestehende Tests und Aufrufer unverändert bleiben. `Localization` ist nur bereit mit
  `1 ≤ suspect_min_cycles ≤ still_cycles`.
- Preis: Ein wirklich eingefrorenes IMU wird (suspect_min_cycles − 1) = 2 Takte (20 ms) später berücksichtigt. In dieser
  Zeit fehlt die Drehung von höchstens 2 Takten (bei 300°/s also 6°), danach ist der Kurs nachgeholt; der Weg dieser zwei
  Takte wurde mit dem alten Kurs gerechnet (bei 60 in/s und 6° unter 0,1 in). Die Zusage aus D-11 „Kursfehler je Takt
  höchstens `still_encoder_deg`“ gilt mit Wert 1; mit Wert 3 gilt die Grenze oben (Test in `test_odometry_suspect.cpp`).
- Restrisiko: Erreicht eine vorgetäuschte Folge doch 3 Takte, wird ihre ganze falsche Drehung nachgeholt. In 80 Logs kam
  das nicht vor (3, 5 und 20 liefern identische Zahlen: keine Folge erreichte 3 Takte). Die Seitenungleichheit der Encoder
  ist geschätzt (`sim_params.json`, `lokalisierung.antriebsencoder`); mit den Messwerten aus D-24 neu prüfen.
- Sichtbar am Roboter: neues Token **`ODO:SUSPECT`** (docs/log_format.md), einmal je wirksam gewordener Folge, vor einem
  `ODO:FALLBACK` derselben Zeile. Mit dem alten Verhalten (Wert 1) stünde es in 79 von 80 Skills-Logs, mit Wert 3 in keinem.
  Zähler für Tests und Auswertung: `suspect_cycles()` (alle Verdachtstakte), `suspect_streaks()` (wirksame Folgen).
- **Verworfen**: Schwelle relativ zum Tempo (`still_encoder_deg` + Anteil des mittleren Wegs). Allein schlechter (Anteil 5 %:
  Runner max. 2,33 in / 3,72°; 10 %: 1,48 in / 2,37°), zusammen mit 3 Takten kein Unterschied zu 3 Takten allein, und der
  Anteil hinge an der geschätzten Seitenungleichheit. Ebenfalls verworfen: Kurs im Verdacht immer aus dem IMU bis zur
  Bestätigung (entspricht Wert 20): gleiche Zahlen in der Simulation, aber 190 ms ohne Drehung bei echtem Ausfall.
- Prüfstand (`bench.py --runs 20 --lokalisierung`, vorher → nachher): Runner straight_48 bestanden 95 → 100 %, Schätzfehler
  0,58 → 0,49 cm; straight_79 80 → 100 %, 0,66 → 0,58 cm; Drehungen Schätzfehler Runner turn_90 0,08 → 0,05°, Stacker
  turn_90 0,21 → 0,08°. Leicht schlechter: square_48x5 Schätzfehler Stacker 0,24 → 0,29 cm, Runner 0,40 → 0,50 cm
  (bestanden Runner 100 → 95 %, ein Lauf); Stacker turn_45 bestanden 15 → 5 % bei kleinerem Schätzfehler (0,08 → 0,05°),
  dort entscheidet die Regelung (Fehler in Ruhe um die 2°-Grenze, vorher wie nachher).
- Prüfstand, Häufigkeit (`ODO:SUSPECT` je Lauf mit Wert 1, also je Verdachtsfolge; untere Grenze für die Zahl der Takte,
  weil das Log nur jeden zweiten Takt eine Zeile schreibt): Runner 11–14 je Lauf in allen kurzen Szenarien (auch turn_45,
  der Roboter steht danach bis Matchende: Encoder-Rauschen im Stand, ohne festes Vorzeichen), square_48x5 26 je Lauf;
  Stacker 1,4–2,2 je Lauf, square_48x5 12. Mit Wert 3: 0 Token in allen 440 Läufen.
- Grenze der Aussage: Die Simulation kennt kein eingefrorenes IMU (ihr Ausfall-Szenario meldet „ungültig“). Dass der
  Ausfall mit Wert 3 erkannt und der Kurs nachgeholt wird, belegen nur die Unit-Tests. Schalter aus: 42 Sim-Logs
  (20 Skills-Läufe, `--demo --seed 1`) ab Zeile 2 byte-gleich zu main.
- Zusammenspiel mit D-19 (PR #155, `ImuPair`): `ImuPair` benutzt `imu_suspect()` zweier `DriveOdometry` mit denselben
  Werten aus config/. Nach dem Merge beider PRs die ImuPair-Tests mit `suspect_min_cycles = 3` laufen lassen.
