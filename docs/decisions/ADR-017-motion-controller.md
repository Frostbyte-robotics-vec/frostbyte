# ADR-017: MotionController selbst, LemLib nur als PID hinter einer Regler-Schnittstelle

Status: angenommen (2. Nov 2026), Ticket D-05. Nummer 017, weil 013–016 auf offenen Branches belegt sind
(S-07: 013, C-03: 014, D-03: 015, D-04: 016).

## Entscheidung
- Bewegungen (`turn_to`, `move_to`, `follow` mit Pure Pursuit) rechnet ein eigener `frostbyte::MotionController`
  in `lib/control/motion_controller.hpp` (Schicht 4). Derselbe Code läuft auf dem Roboter und in der Simulation (ADR-001).
- Schnittstelle wie ein Subsystem (ADR-011): `request(MotionCommand, now_s)` → bool, `state()`, `update(now_s, pose)` →
  Spannung links/rechts. Zustände `idle`, `running`, `done`, `timeout`, `blocked`; jeder Befehl endet in genau einem
  Endzustand, dort 0 V. Ein Befehl ohne endliches Timeout > 0, mit nicht endlichem Ziel oder mit leerem, übervollem
  oder ungültigem Pfad wird abgelehnt (false, Zustand `idle`, 0 V).
- `blocked` = im ganzen Prüffenster (0,5 s) liegt mindestens `blocked_min_effort_v` an, und der Roboter fährt weniger
  als `blocked_min_motion_in` und dreht weniger als `blocked_min_motion_deg`. Nur „Spannung ohne Bewegung“ zählt;
  langsames Annähern ans Ziel (kleine Spannung) und träges Anfahren lösen es nicht aus.
- `move_to`: Fährt der Roboter nach einer Annäherung (näher als `near_in`) über das Ziel hinaus, setzt er zurück,
  statt zu wenden (Lenkfehler auf −90…90° gefaltet). Ohne diese Regel kreiste er in der Simulation ums Ziel.
- Pfade haben eine feste Kapazität (`Path::capacity = 32`), kein dynamischer Speicher.
- Ungültige Pose (NaN/inf, z. B. Sensorausfall): 0 V, und nach dem Ausfall beginnen Blocked-Fenster, Beruhigungszeit
  und dt der Regler neu (Hinweis aus dem KI-Review von PR #28). Das Timeout läuft weiter.
- Einschränkung `follow`: Der Zielpunkt ist der weiteste Schnitt des Vorausschau-Kreises über alle restlichen Abschnitte.
  Läuft ein Pfad innerhalb des Vorausschau-Radius zurück (Haarnadel, enge Schleife), wird er abgekürzt. Solche Pfade
  in einzelne `follow`-/`move_to`-Befehle teilen.
- Regler: eigener `frostbyte::Pid` (`lib/control/pid.hpp`) mit Ausgabegrenze, I-Grenze, i_zone und Anti-Windup
  (keine Integration, solange die Ausgabe in Fehlerrichtung gesättigt ist). Der Controller kennt nur die Schnittstelle
  `frostbyte::Regulator`.
- LemLib-Adapter: `src/lemlib_regulator.hpp` packt `lemlib::PID` hinter `Regulator`. Er liegt in `src/`, weil LemLib-Header
  nur in `hal/pros/` und `src/` stehen dürfen (ADR-003) und ein Regler nicht zur Hardware-Schicht gehört. `lemlib::PID`
  rechnet je Aufruf statt je Sekunde (pid.cpp.o in firmware/LemLib.a ruft weder millis noch micros auf, geprüft mit
  `arm-none-eabi-nm -A firmware/LemLib.a`); der Adapter rechnet ki · T und kd / T mit der festen Taktzeit um.
  Standard ist der eigene Pid (`config::motion_uses_lemlib_pid = false`); der Schalter dient dem Vergleich in D-07.
- Sim-Adapter: `RobotSetup::closed_loop` in `sim/world.hpp` wird je Steuertakt mit der geschätzten Pose (Sensormodelle
  und Odometrie der Simulation, nicht die Wahrheit) aufgerufen; `sim/motion_adapter.hpp` (`motion_loop`) verbindet
  den MotionController damit. Der Steuerblock in `run_match` läuft jetzt vor den Befehlen im selben ms; er ändert weder
  Spannungen der Handsteuerung noch Ereignisse, darum sind alle bisherigen Logs byte-gleich (geprüft mit den
  Skills-Routen, Seeds 1–3, und `--demo`, Seeds 1–2).
- Startwerte (Toleranzen, Verstärkungen, Spurbreite) stehen je Roboter in `config/stacker.hpp` und `config/runner.hpp`,
  Verstärkungen und Spurbreite als TODO(HW) für D-07.

## Warum nicht lemlib::Chassis
- `turnToHeading`, `moveToPoint`, `follow` usw. laufen standardmäßig asynchron (`async = true` in
  `include/lemlib/chassis/chassis.hpp`), also in eigenen Tasks, und `calibrate()` startet die LemLib-Odometrie als
  eigenen Task. Das widerspricht „ein Steuer-Task, 10 ms“ (CLAUDE.md).
- Chassis schreibt die Motoren selbst. Der RuleGuard muss aber jede Ausgabe vor den Motoren sehen (Halt bei 0:00, M-07).
- `lemlib::ExitCondition` misst Zeit mit `pros::millis()`; am Laptop und in der Simulation ist das nicht deterministisch.

## Rat des Advisors (Opus)
Eigener Controller überall ist richtig (gleicher Code in Robot und Sim). Wichtig: ADR-Nummer gegen offene Branches
prüfen; LemLib-Adapter muss im Roboter-Build wirklich linken (geprüft: mit `motion_uses_lemlib_pid = true` ist
`lemlib::PID::update` im ELF); Sim-Haken darf ohne Nutzung kein Byte im Log ändern; Tests für falsches BLOCKED,
±180°, ungültige Timeouts und übervolle Pfade.

## Folgen
- Drive (Schicht 3, „Bewegung zu Pose“) bekommt die Pose als zweiten Parameter von `update()` (ADR-011), sobald
  Routen (A-03) den Controller im Steuer-Task nutzen. Bis dahin sind die Objekte in `src/main.cpp` angelegt, aber
  ungenutzt.
- D-06 (Tuning-Modus) ändert `PidGains` zur Laufzeit; D-07 tunt am Testchassis und vergleicht beide Regler.

## Nachtrag D-12: engere Toleranzen für die Antriebs-Prüfung
- Entscheidung: Weg 1, global enger. `move_tol_in` 1.0 → 0.5 (1,27 cm), `turn_tol_deg` 2.0 → 1.5 in `config/stacker.hpp` und
  `config/runner.hpp`. Die Grenzen der Prüfung (2 cm, 2°) lassen so Reserve für den Unterschied zwischen geschätzter und
  wahrer Pose: der Regler stoppt auf der Schätzung, `drive_check` misst die Wahrheit.
- Warum nicht Weg 2 (`tol=` bei `goto pose`): `goto <NAME> tol=` wird zwar geparst, aber nirgends an den Controller
  weitergereicht (`MotionCommand::move_to` kennt keine Toleranz). Weg 2 wäre eine Schnittstellenänderung in Controller,
  beiden Ausführern und Parser. Das ist ein eigenes Ticket (D-14); die Prüfroute misst so dasselbe Verhalten wie die Skills-Routen.
- Warum Drehtoleranz nur 1,5° und nicht 1,0°: Mit 1,0° braucht jede Drehung in der Simulation etwa 1,5 s; die 40 Drehungen von
  `drive_turns` waren dann bei Matchende (60 s) noch nicht durch (Runner endete mitten in einer Drehung bei −149°). Mit 1,5° endet
  die Route rechtzeitig.
- Nachweis in der Simulation (ungetunte Regler, Seeds 1–5, Stacker allein, der Runner fährt `empty.route`, Prüfrouten mit
  `--field test/fixtures/field_drive.json`). Der Runner ist hier nicht vergleichbar: `field_drive.json` startet ihn bei
  (39,37 / 40 / 180°), er fährt also nicht 2 m geradeaus, und „3420 statt 3600 Grad“ bei `drive_turns` ist die erste Drehung im
  Uhrzeigersinn von 180° aus. Runner-Zahlen stehen deshalb nicht im Nachtrag; D-10 misst ihn am Roboter.
  - Matchzeit, zu der der Routenplan leer ist (`route_step` leer), Skills-Routen, Mittel der Seeds 1–5: Stacker 54,6 s
    (Toleranzen 1,0/2,0) → 55,2 s (0,5/1,5); Runner 56,3 s → 57,6 s, davon 3 von 5 Seeds bis 58,0 s, also bis zum Timeout
    des letzten `goto MIDFIELD_R` (`at 52s`, `timeout=6.0`). Das Ausrollen kostet in der ungetunten Simulation etwa 1 s je Route.
  - Bewegungs-Timeouts schreiben kein `TIMEOUT:` ins Log (nur die Ereigniszähler 0 vorher wie nachher); sichtbar sind sie an der Endzeit.
    `PLACED:` ist in Skills-Routen vorher und nachher 0 (Platzhalter-Koordinaten), die Zahl taugt hier nicht als Vergleich.
  - `drive_straight` Stacker, wahre Pose: Toleranz 1,0 → 6,05 / 6,01 / 6,03 / 3,89 / 6,04 cm (alle 5 Seeds nicht bestanden);
    0,5 → 2,20 / 2,00 / 1,67 / 0,10 / 1,75 cm (3 von 5 bestanden); 0,6 → 2,2 bis 2,6 cm in 4 von 5 Seeds; 0,4 → fast alle
    Läufe laufen bis ins `goto`-Timeout von 8 s, deshalb verworfen.
  - **Kriterium nicht voll erfüllt:** Der Sim-Lauf von `drive_straight` endet bei 0,5 in 2 von 5 Seeds mit 2,00 bzw. 2,20 cm,
    also nicht unter 2,0 cm. Ursache ist der Schätzfehler der ungetunten Simulation (Odometrie weicht 0,5 bis 3,3 cm von der
    wahren Pose ab), nicht die Toleranz; eine engere Toleranz verschiebt das Problem in Timeouts. Die Bestehensfrage klärt D-10 mit
    getunten Reglern am Roboter. `drive_turns` Stacker: Endrichtung 0,56 bis 2,38° (2 von 5 Seeds über 2°), die Route endet bei
    ca. 51 s; dort bleibt „Drehrichtung wechselt“ wie vorher im Bericht, das ist Reglergüte.
- Absicherung: Test in `test/test_motion_controller.cpp` verlangt `move_tol_in·2,54 ≤ 1,5 cm` und `turn_tol_deg ≤ 1,5°` in beiden Configs.
- Rat des Advisors (Opus): Messung je Roboter einzeln, Reserve für Schätzfehler (0,4–0,5″ / 0,75–1,0°), Timeouts statt nur
  Laufzeit zählen (wegen `on_timeout=skip`), Config-Test, totes `tol=` als eigenes Ticket.

## Nachtrag D-14: Toleranz je Befehl
- Entscheidung: durchreichen statt `tol=` aus Format und Parser entfernen. Die Skills-Routen benutzen `goto … tol=1.5` für die
  Loader-Anfahrt, und seit D-12 (global 0,5″) braucht jeder Zwischenpunkt länger; eine weitere Toleranz je Punkt ist der Hebel dafür.
- `MotionCommand::tol_in` (Vorgabe −1, also `MotionConfig::move_tol_in`) ist das letzte Argument von `move_to(...)`, bestehende
  Aufrufe bleiben gültig. `request()` lehnt 0, NaN und unendlich ab; negativ heißt Standard. `follow` nutzt für den Endanflug
  weiter `move_tol_in`.
- Reichweite: `goto <NAME> tol=` wirkt in der Simulation (`SimRouteExecutor`). `goto pose` kennt kein `tol=` (Parser und Format
  unverändert). Der Ausführer am Roboter existiert noch nicht; er reicht `RouteCmd::tol_in` in A-10 genauso durch.
- Tests: `test/test_motion_controller.cpp` (feste Pose 3″ vor dem Ziel: nur weite Toleranz meldet DONE; weite Toleranz endet früher
  und ferner als enge; ungültige Werte abgelehnt) und `test/test_sim_routes.cpp` (geparstes `tol_in` erreicht den Controller).
- Rat des Advisors (Opus): durchreichen, wenn Routen `tol=` benutzen (tun sie); unterscheidendes Testpaar (weit/eng) statt
  „enger als Standard“, weil der Regler beim Ausrollen weiterfährt; zusätzlich Test auf Ausführer-Ebene.

## Nachtrag SIM-48: Querversatz am Ziel
- Befund (20 Läufe, Seed 1–20, Fusion an, Skills-Routen): 220 von 506 `goto` (43 %) liefen in den Timeout statt anzukommen,
  zusammen 1088 s (54 s je Lauf, beide Roboter). Ursache: Näher als `near_in` lenkte `move_to` nicht mehr; stand der
  Roboter dort außerhalb der Toleranz und quer zum Ziel, war der Fahranteil `d·cos(he)` ≈ 0. Dazu lag der P-Anteil kurz
  vor dem Ziel unter der Haftreibung (kS) und der Roboter blieb 0,5–1 in vor dem Ziel stehen.
- Entscheidung (Regler, nicht Toleranz oder Route): (1) Näher als `near_in`, aber außerhalb der Toleranz und mit
  Lenkfehler > `near_turn_deg` (20°) wird nachgedreht. Innerhalb der Toleranz und bei kleinem Lenkfehler bleibt es beim
  Nicht-Nachlenken (kein Kreiseln). (2) `min_move_v`: Mindestspannung zum Ziel, solange es außerhalb der Toleranz liegt und
  der Roboter ausgerichtet ist. Standard 0 (aus); in `config/` 0,8 V, TODO(HW): kS messen (Schätzung 0,6 V).
  Toleranz (D-12, 0,5 in) und Routen bleiben unverändert.
- Nachher (gleiche 20 Läufe): 0 von 560 `goto` im Timeout, Teamscore im Mittel 70,0 → 78,75, keine Regelverstöße.
- Zeit je Zyklus (Abstand der Starts von `goto LOADER_RED_2` bzw. `goto RED_ALLIANCE_2`, 20 Läufe): Stacker 9,5 s (5,1–12,2) →
  6,9 s (4,2–8,7); Runner 7,7 s (5,1–10,0) → 5,7 s (4,5–7,0), Runner 86 → 120 Runden.
- Endabstand der wahren Pose zum Zielpunkt am Schrittende (Stacker `NEUTRAL_R1`: Mittel 1,36 → 0,31 in, max 2,31 → 1,07;
  Runner `RED_ALLIANCE_2`: 1,93 → 0,31 in). Das Log enthält keine TIMEOUT-/BLOCKED-Ereignisse; „Timeout“ heißt hier: Schritt
  dauerte so lange wie sein Timeout. D-12-Prüfungen (`test_sim_routes`) und alle 650 Laptop-Tests grün.
- Am Roboter: bleibt er knapp vor dem Ziel stehen, `min_move_v` auf gemessenes kS plus Reserve setzen; auf Pendeln an der
  Toleranzgrenze achten (0,8 V kann nach dem Überfahren Vor und Zurück auslösen).

## Nachtrag D-16 (30. Nov 2026): Bremswunsch nach dem Ende einer Bewegung
- Anlass: SIM-49 misst, dass der Roboter nach „done“ ausrollt (Stacker turn_180: 1,6° bei done, 2,9° in Ruhe). Am
  Roboter wirkt der Bremsmodus eines V5-Motors nur über `brake()`; `move_voltage(0)` (`set_voltage_v(0)`) löst ihn.
- `MotionOutput::brake` (neues Feld am Ende): true in done, timeout und blocked, bis zum nächsten Befehl. Nicht vor dem
  ersten Befehl (idle) und nicht bei Pose-Ausfall mitten in der Fahrt (0 V wie bisher, kein Bremsen ohne Wissen über
  die Lage). Folgt eine Bewegung direkt auf die nächste, gilt der Wunsch höchstens einen Takt.
- `DriveBrake` (`lib/control/drive_brake.hpp`): off, coast, brake, hold. `config::drive_brake` je Roboter, Standard
  **off** = genau das Verhalten vor D-16 (kein `brake()`), TODO(HW) bis zur Hardware-Prüfung von D-16.
- `GuardCommand::drive_brake` (neues Feld am Ende) trägt den Wunsch durch den RuleGuard; `brake` (alle Motoren) bleibt
  für Disabled und Matchende. Verdrahtung bis `Motor::stop()` macht A-10 (Kriterium dort), denn heute schreibt noch kein
  Roboter-Code die Antriebsmotoren.
- Simulation: `RouteRunner::brake_requested()`; das Fahrmodell bremst je Modus mit Werten aus
  `roboter.<name>.bremse` (optional, schaetzung): brake = wie 0 V an der Kennlinie, coast = Haftreibung +
  `coast_kv_anteil`·kV, hold = `hold_a_in_s2` (≤ mu·g) bis zum Stillstand. Fehlt ein nötiger Wert: Fehler statt Raten.
  Die Totzeit (SIM-50) verzögert den Bremswunsch wie die Spannung. `closed_loop`/`motion_adapter` bremst nie.
  `off` ist byte-gleich zu vorher (Skills, `--demo`, Antriebsprüfungen; `test/cli_gains.cmake`).
- Welcher V5-Modus `move_voltage(0)` entspricht, ist nicht gemessen; „brake = wie 0 V“ ist eine Annahme des Modells.

## Nachtrag D-15 (6. Dez 2026): Trapezprofil und Vorsteuerung als eigener Modus
- `lib/control/motion_profile.hpp`: `TrapezProfile` (aus dem Stand in den Stand, Dreieck bei kurzer Strecke, `sample(t)`
  ist eine reine Funktion der Zeit, ab `duration_s()` exakt auf der Strecke) und `Feedforward`
  (V = kS·sgn(v) + kV·v + kA·a; in Ruhe wirkt kS in Beschleunigungsrichtung). Kein PROS, kein dynamischer Speicher.
- `MotionConfig::mode` (`pid` | `profile`) und die Felder `ff_ks_v`, `ff_kv_v_per_in_s`, `ff_ka_v_per_in_s2`,
  `profile_v_max_in_s`, `profile_a_max_in_s2`, `profile_turn_v_max_deg_s`, `profile_turn_a_max_deg_s2`, alle am Ende
  (Designated Initializers in config/ bleiben gültig). Standard und Wert in config/: **pid** (byte-gleiche Sim-Logs).
- Im Modus profile planen `move_to` und `turn_to` das Profil im ersten gültigen Pose-Takt (`request()` kennt die Pose
  nicht) über den Startabstand bzw. den gewrappten Startwinkel. Der PID regelt nur den Abstand zur Referenz
  ((Restweg − Referenz-Restweg), bei `move_to` wie der Fahranteil auf die Blickrichtung projiziert:
  (d − Referenz-Restweg)·cos Lenkfehler), dazu kommt die Vorsteuerung. Ohne die Projektion ergab ein schräger Start sofort
  den Fehler d₀·(cos − 1) < 0, und der Roboter fuhr beim Eindrehen rückwärts (Test: bis 0,8 in bei 60°; Fund des Advisors). Drehung: dieselben kS/kV/kA je Rad, umgerechnet über
  `track_width_in/2` (keine eigenen Dreh-Werte). `move_to`: die Vorsteuerung wird mit max(0, cos Lenkfehler) gewichtet,
  damit sie quer oder abgewandt nicht in die falsche Richtung schiebt.
- Nach Profilende greift exakt der alte Weg (Referenz 0): `near_in`, `approached_`, `min_move_v` (gilt weiter, damit
  der Endanflug vergleichbar bleibt), Blocked, Timeout. **Beruhigung (settle) zählt erst nach Profilende**: ohne das
  meldete der Regler done mit Restgeschwindigkeit, und der Roboter rollte aus (erster Prüfstandslauf: Stacker
  straight_48 in Ruhe 70 % bestanden, Überschwingen klein, Fehler in Ruhe groß).
- Ungültige Grenzen (≤ 0, NaN) → dieser Befehl fährt wie im Modus pid (Test). config/ wird per Test geprüft: Grenzen > 0
  und Vorsteuerung bei v_max und a_max ≤ max_volts − 2 V (Reserve für den PID; sonst kappt `mix()` die Korrektur).
- Annahme: jedes Profil startet aus dem Stand (v0 = 0). In Ketten ohne Halt (follow, direkt folgende goto) stimmt das
  nicht genau; `follow` bleibt ohne Profil.
- S-Profil (Ruckbegrenzung) **nicht gebaut**: das Trapez gewinnt im Prüfstand schon klar; S kostet Zeit, die in den
  Skills-Routen bereits fehlt (siehe unten). Kommt nur mit eigenem Ticket, wenn am Roboter Rucken stört (Räder rutschen).
- `--gains`: `motion.mode` ist Text (`pid`, `profile`), die Zahlfelder heißen wie im C++-Code; `bench.py --sweep` kennt
  `<roboter>.motion.mode=pid,profile`.

Prüfstand (tools/bench.py, 10 Szenarien × 10 Seeds, nominal + 8 gestreute Varianten `--perturb 8`, realistic,
Grenze 2 cm / 2° in Ruhe). Die Vorsteuerwerte in config/ sind die Nennwerte aus sim_params.json; darum zählt die
schlechteste Variante (kS/kA ±30 %, kV ±15 %), nicht der Nennlauf.

| Roboter | Modus | bestanden | schlechteste Variante | mit `--fehler` (bestanden / schlechteste) | Dauer Mittel |
| --- | --- | --- | --- | --- | --- |
| Stacker | pid | 85 % | 73 % | 84 % / 71 % | 6,7 s |
| Stacker | profile | **96 %** | **79 %** | **98 % / 84 %** | 7,4 s |
| Runner | pid | 94 % | 83 % | 93 % / 79 % | 5,1 s |
| Runner | profile | **99 %** | **90 %** | **99 % / 90 %** | 6,5 s |

- Größter Gewinn bei Drehungen (Stacker turn_180 41 → 89 %, Runner 79 → 100 %) und kurzen Geraden (Stacker straight_12
  73 → 100 %). Schwach bleibt turn_90. Alle Szenarien starten ausgerichtet (offset_24x3 ≈ 7°); ein Szenario mit schrägem Start
  gehört zu D-17.
- Preis: Geraden dauern länger (Runner straight_79 2,2 → 3,2 s), weil v_max (35/36 in/s) unter der Höchstgeschwindigkeit
  (~58 in/s) liegt, um 2 V Reserve zu halten.
- Skills-Routen (20 Läufe, `--gains` beide profile): Punkte Median 81 = 81, aber 10-%-Quantil 70,5 → 61; keine
  Regelverstöße. Genauer, aber langsamer kostet in den heutigen Routen Punkte.
- **Entscheidung: Standard bleibt pid.** Profile ist wählbar (`config::*::motion.mode` bzw. `--gains`). Umschalten erst,
  wenn kS/kV/kA gemessen sind (SIM-08/D-10) und die Profilgrenzen auf Zeit getunt sind (Folgeticket D-17).
- Rat des Advisors (Opus): nur Trapez, Felder ans Ende, Regressionstest pid und reine Vorsteuer-Prüfung mit PID = 0,
  Vergleich nur mit `--perturb` (sonst kennt die Vorsteuerung das Modell perfekt), `min_move_v` nach Profilende
  unverändert, Byte-Gleichheit prüfen, ohne klaren Gewinn bleibt pid Standard; vor /finish: Planabweichung wie `along`
  projizieren (schräger Start), danach Prüfstand und Skills-Vergleich wiederholen (Zahlen oben sind nach dem Fix).

## Nachtrag D-17 (6. Dez 2026): Profilgrenzen getunt, Szenario „schräger Start“
- Neues Prüfstand-Szenario `skew60_40` (tools/bench.py): Start 60° schräg zum Ziel, 40 in. Profile besteht es zu 100 %
  (pid 96 % Stacker / 97 % Runner, Gegenlauf 74 % / 100 %); der Zeitaufschlag ist so groß wie bei den anderen Fahrten.
  Keine Reglerkorrektur nötig.
- Woher die Skills-Punkte fehlen (20 Läufe, D-15-Grenzen): keine Timeouts, kein BLOCKED; beide Modi erreichen jeden
  Schritt. profile verliert nur über Zeit: Zyklen enden später, dadurch weniger Punkte am Ende. Zeit ist der Hebel.
  goto-Längen: Stacker 26–35 in, Runner 30–86 in.
- Sweep nur auf der 2-V-Reservegrenze (kS + kV·v_max + kA·a_max = max_volts − 2 V; darunter wäre nur langsamer,
  darüber verletzt es den Reservetest). Drehen ebenso, Radweg je Grad = track_width_in/2 im Bogenmaß.
  Grob mit 5 Läufen × 9 Varianten, die besten mit 10 Läufen × 9 Varianten (`--perturb 8`) bestätigt:

| Roboter | Grenzen (fahren a/v · drehen a/v) | bestanden | schlechteste Variante | mit `--fehler` | Dauer Mittel |
| --- | --- | --- | --- | --- | --- |
| Stacker | pid | 86 % | 75 % | 85 % / 74 % | 6,31 s |
| Stacker | D-15: 40/35 · 400/200 | 97 % | 81 % | – | 6,99 s |
| Stacker | **D-17: 60/31,2 · 200/326** | **100 %** | **100 %** | 98 % / 81 % | 6,92 s |
| Runner | pid | 94 % | 84 % | 94 % / 81 % | 4,82 s |
| Runner | D-15: 50/36 · 480/240 | 99 % | 91 % | – | 6,06 s |
| Runner | **D-17: 70/33,9 · 800/320** | **100 %** | **99 %** | 97 % / 90 % | 5,89 s |

  (Einheiten: in/s², in/s, °/s², °/s. 11 Szenarien inkl. skew60_40, darum nicht direkt mit der D-15-Tabelle vergleichbar.)
- **Gegenlauf auf frischen Seeds** (Auswahl und Bestätigung oben liefen auf denselben Seeds 1–10 und Varianten
  `--perturb-seed 1`, die 100 % sind also geschönt): `--seed 11 --perturb-seed 2`, 10 Läufe × 9 Varianten.
  Stacker profile 97 % / schlechteste 75 % gegen pid 83 % / 66 %; Runner profile 98 % / 91 % gegen pid 95 % / 86 %.
  Die Reihenfolge hält. Schwach bleiben die Drehungen: Stacker turn_45 und turn_90 je 89 %, Runner turn_180 78 %
  (auf den Auswahl-Seeds 100 %).
- Fahren: a_max ≈ 60–70 ist der beste Kompromiss. Kleiner verliert bei kurzen Strecken (Dreieck), größer kostet v_max.
  Stacker-Drehung: größere Dreh-a (300–800) verfehlen turn_90/turn_180 öfter (Ursache nicht untersucht), 200 besteht alles.
  Runner-Drehung: 800 bestand auf den Auswahl-Seeds alles, im Gegenlauf turn_180 nur 78 %; die Drehgrenzen sind
  darum die unsicherste Zahl dieses Nachtrags.
- Skills-Routen (20 Läufe, beide profile mit D-17-Grenzen): Median 81 (pid 81), 10-%-Quantil 66 (D-15 61, pid 70,5),
  Mittel 77,5 (pid 78,75). Besser als D-15, aber pid bleibt vorn, weil v_max wegen der Reserve unter der
  Höchstgeschwindigkeit (~58 in/s) liegt und lange Fahrten länger dauern.
- **Entscheidung: Standard bleibt pid.** Die D-17-Grenzen stehen in config/ (byte-gleiche Sim-Logs, da mode = pid) und
  sind die Empfehlung, sobald kS/kV/kA am Roboter gemessen sind (SIM-08/D-10). Dann Grenzen mit derselben Formel neu
  rechnen und den Vergleich wiederholen.
- 2-V-Reserve unverändert: kS/kV/kA sind Schätzungen; eine Lockerung ließe sich nur mit Varianten begründen, die
  selbst auf Schätzungen beruhen.
- Gemessen ohne SIM-53 (Akku-Einbruch, Drehreibung; PR #149 noch offen). Die Drehgrenzen sind vorläufig: nach dem Merge
  von SIM-53 die Drehungen mit `--fehler` neu messen, nicht mit diesen Zahlen vergleichen.
- Nachrechnen: `python3 tools/bench.py --robot stacker --runs 10 --perturb 8 --sweep "stacker.motion.mode=pid,profile"`
  (ebenso runner; die D-17-Grenzen stehen schon in config/).
- Rat des Advisors (Opus): erst klären, woher die Skills-Punkte fehlen (Timeouts oder Zeit), nur Paare auf der
  Reservegrenze sweepen, Reserve und Standard pid nicht anfassen, keine Reglerkorrektur in D-17, SIM-53-Vorbehalt notieren.
