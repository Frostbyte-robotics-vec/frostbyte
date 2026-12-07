# ADR-058: Partikelfilter (MCL) aus Odometrie und Distanzsensoren

Status: angenommen (6. Dez 2026), Ticket D-22. Zuschnitt mit dem Advisor (Opus) abgestimmt: eigener Zufallsgenerator in lib/,
Einbau als eigene Klasse neben Localization (kleine Berührung mit den offenen PRs #155–#158), Byte-Gleichheit mit main als Beweis,
dass "aus" nichts ändert. Abweichung vom Rat: Der Advisor schlug vor, Verdeckung gegen die Schätzung zu prüfen; umgesetzt ist die
Prüfung gegen die ganze Wolke (siehe unten), weil mit falscher Startpose sonst gute Messwerte abgelehnt würden. Der Advisor hat das
im Review bestätigt.

## Kontext
D-21 (ADR-056) korrigiert eine Koordinate gezielt an einer Wand (Routen-Befehl). Der Partikelfilter (Monte-Carlo-Lokalisierung,
nicht zu verwechseln mit dem Mehrfachlauf der Simulation, SIM-06) schätzt die Pose laufend aus der Odometrie und den vier
Distanzsensoren, ohne dass der Roboter dafür anhalten oder sich zur Wand stellen muss.

## Entscheidung
- **Zufall** `lib/core/rng.hpp`: splitmix64, `uniform()` aus den oberen 53 Bit, `gaussian()` als eigenes Box-Muller. Kein
  `std::normal_distribution`: seine Folge unterscheidet sich zwischen libc++ (Mac) und libstdc++ (CI) und bräche "gleicher Seed =
  byte-gleiches Ergebnis". `sim/rng.hpp` bleibt unverändert (sonst verschieben sich alle Zufallsströme der Simulation).
- **Filter** `lib/estimation/particle_filter.hpp`, `ParticleFilter<N>` (N zur Übersetzungszeit, `std::array`, kein `new`).
  Zustand je Partikel: x, y, Heading (mit gerechnetem cos/sin), Gewicht. Bewegungsmodell: Odometrie-Bewegung des Takts im
  Roboterrahmen, Rauschen = Grundrauschen + Anteil des gefahrenen Wegs. Messmodell: erwarteter Strahl bis zur nächsten Wand
  (`expected_wall_range`, dieselbe Geometrie wie `wall_fix`, das unverändert bleibt), Gauß plus Ausreißeranteil (hält Gewichte
  von Null weg), Gewichte nach jedem Sensor normiert (kein Unterlauf). Resampling systematisch, ein Zufallswert je Aufruf, nur
  wenn n_eff unter einen Anteil von N fällt. Schätzung = gewichteter Mittelwert, Heading zirkulär (atan2 der Summen).
- **Abgelehnte Sensoren** (zählen nicht): ungültig, unsicher, außerhalb der Reichweite, oder verdeckt = kürzer als der kürzeste
  erwartete Wert aller Partikel minus Spielraum. Gegen die Wolke und nicht gegen die Schätzung geprüft: mit falscher Startpose
  wäre sonst jeder gute Messwert "verdeckt". Sensoren ohne endliche Einbaulage (TODO(HW)) gelten als nicht verbaut.
- **Einbau** `lib/estimation/mcl_localizer.hpp`, `MclLocalizer<N>`: einmal je Steuertakt nach `Localization::update()`. Folgt der
  Bewegung der benutzten Pose, liest nur im `every_n_cycles`-ten Takt die Sensoren (Lesefunktion wird nur dann aufgerufen) und
  rückt **x und y** der Pose um `gain` mal Abstand zur Schätzung, höchstens `max_correction_in` je Korrektur
  (`Localization::shift_pose`, dieselbe Verschiebung wie beim Wand-Reset). Das **Heading bleibt bei der IMU** (ADR-053). Neuer Lauf
  (`Localization::start_count`) setzt die Wolke neu um die Startpose. Korrekturen zählen im nächsten predict nicht als Bewegung.
- **Aus ist der Standard**: `config::<roboter>::mcl.enabled = false`, `static_assert` verlangt mit `enabled` verbaute
  Distanzsensoren und gültige Werte. Der Filter liegt als static/global (nicht auf dem Stack des Steuer-Tasks).
- **Simulation**: Schalter `sensoren.mcl.aktiv` (nur der Schalter, die Filterwerte stehen in config/ wie bei GPS/IMU2); braucht
  `lokalisierung.aktiv` und `distanz.aktiv`. Der Filter benutzt in der Simulation denselben Code und dieselben config/-Werte.
  Vergleich: `python3 tools/mcl_compare.py`.

## Rechenzeit
Laptop (Test `ParticleFilter: Rechenzeit…`, CMake ohne Build-Typ = ohne Optimierung, also eher pessimistisch): ≈ 23 µs je Takt (predict + update, 4 Sensoren) bei N = 200. Das Brain (Cortex-A9,
667 MHz, keine schnelle Fließkomma-Mathe-Bibliothek) ist grob 20–50× langsamer: **etwa 0,5–1,2 ms je Takt** bei N = 200, bei
N = 150 entsprechend weniger. Das Budget ist 2 ms je 10-ms-Takt für die Lokalisierung insgesamt; daher
**N = 150 und `every_n_cycles = 2`** als Startwert (halbiert die mittlere Last, die Messungen kommen ohnehin nur mit etwa
10–20 Hz). Die Messung am Brain steht unter Hardware-Prüfung aus (Zykluszeit im Log, F-04); bei Überschreitung zuerst
`every_n_cycles` erhöhen, dann N senken. Ein Test mit großzügiger Grenze (500 µs auf dem Laptop) schützt vor groben Rückschritten,
ersetzt aber die Messung nicht.

## Vergleich in der Simulation (20 Läufe, Seed 1, Skills-Routen, Positionsfehler gegen die wahre Pose in Zoll)
"Ende" = letzte Logzeile (Matchende), nicht das Ende einer einzelnen Route.
Alle Modellzahlen sind Schätzwerte (`sim_params.json`, "schaetzung"); das Ergebnis zeigt die Richtung, nicht Zentimeter.

| Rauschen | GPS | MCL | Stacker Ende Mittel / P95 | Runner Ende Mittel / P95 |
|---|---|---|---|---|
| realistic | mit | aus | 0,10 / 0,21 | 0,10 / 0,20 |
| realistic | mit | an | 0,97 / 2,69 | 0,29 / 1,34 |
| realistic | ohne | aus | 1,12 / 2,67 | 2,56 / 5,78 |
| realistic | ohne | an | 1,34 / 4,97 | 0,88 / 4,22 |
| harsh | mit | aus | 0,20 / 0,41 | 0,22 / 0,54 |
| harsh | mit | an | 0,70 / 2,76 | 0,76 / 2,36 |
| harsh | ohne | aus | 3,00 / 5,39 | 11,37 / 21,67 |
| harsh | ohne | an | 1,24 / 3,45 | 1,57 / 4,97 |

**Ergebnis:** Ohne GPS hilft der Filter deutlich, wenn die Odometrie schlecht ist (harsh: Runner 11,4 → 1,6 in, Stacker 3,0 → 1,2 in;
realistic Runner 2,6 → 0,9 in), bei guter Odometrie (realistic, Stacker) bringt er nichts (1,1 → 1,3 in). **Mit GPS macht er es
schlechter** (0,1 → 0,3…1,0 in): das GPS ist in der Simulation schon auf etwa 0,1 in genau, und das Rauschen der Schätzung des Filters
(etwa 1 in, nicht einzeln gemessen) kommt obenauf. Empfehlung daher: **MCL nur ohne GPS einschalten** (bzw. wenn das GPS am Feld ausfällt); am Roboter erst
nach der Hardware-Prüfung. Das GPS-Modell der Simulation ist geschätzt; am echten Feld (Metallzaun, Reflexionen) kann es schlechter
sein, dann ändert sich das Bild.

## Stolperfallen
- Versuch, das Heading der Partikel jeden Takt neu aus dem IMU-Heading zu setzen (statt die Drehung aufzusummieren): schlechter
  (z. B. harsh ohne GPS Runner 8,3 statt 1,6 in; mit GPS Stacker 1,3 statt 0,7 in). Die Heading-Streuung der Wolke fängt offenbar
  den Fehler des IMU-Headings mit ab; deshalb bleibt es beim Aufsummieren mit kleinem Rauschen.
- Das Messmodell muss zur Streuung der Wolke passen: bei σ_Messung = 0,6 in und einer Wolke von 10 in fand der Filter die
  Wahrheit nicht (kein Partikel nahe genug am Gewichtsgipfel). Startwert 1,5 in; bei besserem Sensor erst die Wolke verkleinern.
- Zwei Sensoren allein können mehrdeutig sein (ein Strahl auf die x-Wand, einer auf die y-Wand erlauben zwei Posen). Die Reichweite
  des PROS-Sensors (bis etwa 78 in nutzbar) deckt auf dem 144-in-Feld nicht immer alle vier Wände ab; Tests nutzen deshalb 120 in.
- Der Filter korrigiert nur x und y. Ein falsches IMU-Heading (Kalibrierung) bleibt falsch und verschmiert die Wolke.

## Nachweise
- Determinismus mit Filter an: `params_harsh_nogps_mcl` (lokalisierung, distanz, mcl an, GPS aus), 20 Skills-Läufe, `--noise harsh
  --seed 1`, zweimal → 40 CSV ab Zeile 2 identisch (von Hand; nicht in `test/cli_determinism.cmake`, das nur mit Fixtures läuft).
- Byte-gleich: main gegen Branch, 20 Skills-Läufe + `--demo --seed 1` + `bench.py --lokalisierung --runs 3` → 175 CSV ab Zeile 2
  identisch (`mcl.aktiv` aus).
- Tests: Rng (Referenzwerte splitmix64), Filter (Konvergenz aus 10 in Startfehler, Verdeckung/ungültig/unsicher, Heading-Naht,
  nicht endliche Eingaben, Determinismus, Rechenzeit), MclLocalizer (Rampe, every_n_cycles, aus, neuer Lauf, ohne Messung).
