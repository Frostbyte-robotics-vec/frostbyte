# ADR-008: Fahrmodell der Simulation

Status: angenommen (1. Nov 2026), Ticket SIM-02. Der Advisor (Opus) hat den Entwurf vor der Umsetzung geprüft.

## Entscheidung
- `sim/drive.hpp/.cpp` (nur Laptop): `sim::DriveModel` für einen Differentialantrieb. Eingang `step(dt_s, links_V, rechts_V)`, Ausgang wahre Pose (`x_in`, `y_in`, `h_deg`) und je Seite Weg und Tempo am Boden (`links_in`, `links_in_s`, …) – dort docken die Encoder-Modelle aus SIM-03 an.
- Jede Seite folgt der Kennlinie `V = kS·sgn(v) + kV·v + kA·a`, gerechnet direkt am Rad in in/s, in den Einheiten von `roboter.<name>.antrieb` in `sim/sim_params.json`. Haftreibung (bei |V| ≤ kS keine Bewegung) und Anhalten beim Vorzeichenwechsel wie in `hal/sim/sim_motor.hpp`. `SimMotor` wird nicht wiederverwendet: er rechnet in Grad am Motor, die Umrechnung bräuchte Raddurchmesser und Übersetzung, die nach `config/` gehören und noch TODO(HW) sind.
- Kinematik: `v = (vL + vR)/2`, `ω = (vR − vL)/spurbreite`. Integration halbimplizit mit dem Heading in der Mitte des Schritts (bleibt auf Kreisbögen, Test über 20 s). Zustand in Grad wie überall; Bogenmaß nur lokal für cos/sin.
- **Schlupf** nur als Grenze der Bodenbeschleunigung je Seite: `|a| ≤ mu·g` (`g` aus `welt.g_in_s2`). `masse_lb` geht nicht ein (steckt in kA; `mu·g` ist massenunabhängig). Durchdrehende Räder (Rad schneller als Boden) werden nicht modelliert: dafür fehlt die Radträgheit.
- **Spannung**: neue Einträge `roboter.<name>.antrieb.motor_max_V` (12 V, V5-Motor) und `roboter.<name>.akku.spannung_V` (Schätzung 12,8 V). Der Befehl wird auf `±min(motor_max_V, Akku)` begrenzt. Kein Spannungseinbruch über die Zeit (keine Quelle dafür). Wie bei `SimMotorParams` keine Zahl im Code.
- **Kein Rauschen** im Fahrmodell: sim_params hat dafür keine Werte. `Rng` bleibt in SIM-02 unbenutzt.
- **Heading-Konvention** (bisher nur Annahme des Viewers, docs/notes.md SIM-07): Ursprung Feldmitte, 0° = +x = rote → blaue Station, gegen den Uhrzeigersinn positiv, `h_deg` in (−180, 180].
- Welt: je Roboter mit Startpose ein `DriveModel`, Reihenfolge je ms: Steuerung → Log des Zustands bei t → Physik t → t + schritt. Noch kein Regler, daher 0 V: die Haftreibung hält den Roboter an der Startpose (Welt-Test mit `field_min.json`: letzte Zeile hat tx/ty/th = Startpose). Ohne Startpose (null in field.json, heute bei allen echten Posen) kein Modell, Pose-Zellen bleiben leer – deshalb ist die CLI-Ausgabe mit dem echten field.json unverändert gegenüber SIM-01; das belegt nur, dass der Einbau nichts anderes verändert, nicht das Modell.
- Tests nur mit Fixture-Werten (`test/fixtures/sim_params_min.json` bzw. Werte im Test), Posen mit `Approx` (sin/cos können zwischen glibc und Apple-libm im letzten Bit abweichen).

## Folgen / offen
- Beide Seiten sind unabhängig und benutzen dasselbe kA auch für die Drehung. Die Drehträgheit ist damit vereinfacht; SIM-08 kann ein eigenes kA für Drehung (`kA_dreh`) ergänzen, wenn die Systemidentifikation es zeigt.
- Kopplung an `hal::Motor` (Regler sehen Motoren, nicht Seiten) kommt mit dem Regler- bzw. Routen-Ticket; dann braucht es Raddurchmesser und Übersetzung aus `config/`.
- Schlupf greift mit den heutigen Schätzwerten nie (12 V aus dem Stand ≈ 228 bzw. 326 in/s² < mu·g ≈ 347 in/s²).

## Nachtrag SIM-50 (30. Nov 2026): Fehlerquellen, schaltbar
- Block `roboter.<name>.fehlerquellen` in `sim/sim_params.json`: `aktiv`, `totzeit_ms`, `asymmetrie`,
  `encoder_aufloesung_in`, `imu_aufloesung_deg` (alle Schätzungen). Fehlt der Block oder ist `aktiv` false, sind alle
  Werte 0 und die Logs byte-gleich wie vorher (`test/cli_faults.cmake`; Skills-Routen, `--demo` und Antriebsprüfungen
  vorher/nachher verglichen). Im Repo steht er auf `false`, damit frühere Messungen vergleichbar bleiben;
  `tools/bench.py --fehler` schaltet ihn in einer Kopie ein (keine zweite Parameterdatei mit Modellzahlen).
- Totzeit: Ring der Spannungen je ms (`totzeit_ms` Vielfaches von `schritt_ms`). Bei 0:00 wirkt trotzdem 0 V
  (Spielregel), geprüft über `RunResult::effective_volts_at_end`.
- Auflösung: Encoder/Tracking-Rad auf die **Summe** gerundet (Schrittweite = Differenz zweier gerundeter Summen, kein
  Driften durch Runden je Takt); IMU-Messwert in Stufen.
- Asymmetrie: Faktor auf die wirksame Spannung je Seite (links 1 + x, rechts 1 − x), x je Lauf gleichverteilt in
  [−a, a] aus eigenem Zufallsstrom (Kennzahl 4). Nicht mit dem Rauschprofil skaliert (ist ein Bauteil-, kein Rauschwert).
- Nicht hier: Bremsmodus (D-16: braucht einen Bremswunsch vom Regler bis `brake()` in der HAL, sonst bremst nur die
  Simulation), Akku-Einbruch und Drehschlupf (SIM-53). Browser-Livesim liest den Block nicht (Parität unverändert).

## Nachtrag SIM-53 (6. Dez 2026): Akku-Einbruch und Drehreibung, schaltbar
- Zwei weitere Felder im Block `roboter.<name>.fehlerquellen`, bei `aktiv: true` Pflicht (wie die SIM-50-Felder;
  0 = aus): `akku_einbruch_V_pro_V` und `dreh_reibung_V`. In `sim_params.json` Schätzungen 0,05 und 0,5 (je Roboter),
  in den Test-Fixtures 0. `DriveParams` und `load_drive_params` bleiben unverändert (Motion-Tests, `closed_loop`,
  Livesim unberührt). Die Livesim im Browser liest den Block weiterhin nicht.
- **Akku-Einbruch:** ein Akku für beide Seiten, einmal je Schritt vor beiden Seiten berechnet:
  U_akku = max(0, akku_V − k · (|V_l − kV·v_l| + |V_r − kV·v_r|)), V auf ±motor_max begrenzt, wirksame Grenze
  min(motor_max, U_akku). Die Momentanspannung |V − kV·v| (= kS + kA·a am Rad) ist das Maß für den Strom; ein Durchgang,
  keine algebraische Schleife. Herleitung für SIM-08: Strom je Seite ≈ n_Motoren · |V − kV·v| / R_Wicklung, Einbruch =
  R_innen · Strom, also k = R_innen · n_Motoren / R_Wicklung (Schätzung 0,15 Ω · 3 / ~9 Ω ≈ 0,05). Messung: Akkuspannung
  bei einem Vollgas-Start loggen, k = ΔU / Σ|V − kV·v|.
  - |…| zählt Rückspeisung (Bremsen, Gegenlenken) als Verbrauch: konservativ, der Akku steigt nie über den Nennwert.
  - Wirkt erst, wenn U_akku < motor_max (12 V). Bei 12,8 V nominal kaum (Vollgas-Start 1,2 V Einbruch → 11,6 V), bei
    11,5 V (`--perturb`) deutlich. Darum ändert er im Prüfstand mit Nennakku fast nichts.
  - Nur Antriebsmotoren; Lift, Arm und Intake ziehen am Roboter auch Strom (bewusst ausgelassen).
- **Drehreibung (Reifen schrubben):** Gegenspannung auf den Drehanteil, rechts −f·d, links +f·d mit
  d = (v_r − v_l)/(|v_l| + |v_r|) ∈ [−1, 1], im Stand aus den Spannungen, 0/0 = 0. Nach Begrenzung und Asymmetrie
  (wirkt am Boden). Punktdrehung: Radtempo (V − kS − f)/kV; im Stand hält eine Drehspannung bis kS + f; geradeaus
  exakt unverändert (d = 0); auf Bögen bremst sie nur die Drehung, die Vorwärtsgeschwindigkeit bleibt (Test).
  - Verworfen: f als zusätzliche Haftreibung je Seite in Fahrtrichtung. Kürzt sich in der Drehrate heraus
    (beide Seiten gleich gebremst) und bremst auf Bögen fälschlich die Vorwärtsfahrt (der Bogen-Test fand das).
  - Kein sgn(ω): d ist stetig, kleine Lenkkorrekturen flattern nicht.
  - Ein stehendes Rad treibt das Schrubben nie allein an: steht eine Seite, verringert die Gegenspannung nur eine
    Spannung in Gegenrichtung (bis 0). Sonst führe bei f > kS (z. B. `--perturb` mit kS −30 %) das innere Rad einer
    Schwenkdrehung durch Reibung los (Test „Schwenkdrehung, f > kS“).
  - Bremsmodi (D-16): `brake` bleibt „wie 0 V“, also mit Schrubben; `coast` bekommt die Gegenspannung in der
    Verzögerung; `hold` unverändert (der Motor hält ohnehin bis zum Stillstand). Ohne SIM-53-Effekte rechnen alle
    Modi wörtlich wie vorher.
  - Messung: bei gleicher Spannung Radtempo bei Punktdrehung und geradeaus vergleichen, f = kV · (v_gerade − v_dreh).
- Aus = byte-gleich geprüft: Skills (3 Läufe), `--demo` (2 Läufe) und Skills mit `aktiv: true` und beiden neuen Feldern 0
  gegen die Logs vor SIM-53; `test/cli_faults.cmake` grün. Ein Welt-Test (`run_match`) prüft, dass die Werte aus
  `FaultParams` im Fahrmodell ankommen (schlägt ohne die Zeilen in `world.cpp` fehl).
- Prüfstand `bench.py --fehler --runs 10` (pid, realistic), Fehler in Ruhe (Mittel) / bestanden / Dauer, vorher →
  nachher; „nur f“ = Einbruch 0, nur Drehreibung:

  | Roboter | Szenario | vorher | nachher | nur f |
  | --- | --- | --- | --- | --- |
  | Stacker | turn_45 | 0,40° / 100 % / 1,68 s | 0,87° / 100 % / 0,88 s | 0,87° / 100 % / 0,88 s |
  | Stacker | turn_90 | 2,69° / 0 % / 1,24 s | 0,05° / 100 % / 1,72 s | 0,11° / 100 % / 1,72 s |
  | Stacker | turn_180 | 2,44° / 0 % / 1,54 s | 0,61° / 90 % / 2,81 s | 0,35° / 100 % / 2,96 s |
  | Runner | turn_45 | 0,60° / 100 % / 0,64 s | 0,89° / 100 % / 1,07 s | 0,89° / 100 % / 1,07 s |
  | Runner | turn_90 | 0,40° / 100 % / 1,29 s | 0,42° / 100 % / 0,68 s | 0,43° / 100 % / 0,68 s |
  | Runner | turn_180 | 1,41° / 100 % / 1,20 s | 0,40° / 100 % / 1,73 s | 0,40° / 100 % / 1,48 s |

  Geraden, diag und offset unverändert (± 0,1 cm, gleiche Dauer); square_48x5 Runner 90 → 100 %. Die Dreh-Änderungen
  kommen vom Schrubben (Spalte „nur f“), der Einbruch wirkt mit Nennakku kaum. Schrubben bremst das Ausrollen nach
  done (kleinerer Fehler in Ruhe), ändert aber die Dauer je nach Winkel in beide Richtungen. Die Drehgüte im Prüfstand
  hängt also stark von f ab, das nie gemessen wurde: Regler nicht auf diese Schätzung tunen.
- `--fehler` umfasst ab SIM-53 auch Einbruch und Schrubben. Die `--fehler`-Zahlen im ADR-017-Nachtrag D-15 und im
  ADR-052-Nachtrag SIM-51 sind ohne diese Effekte gemessen und nicht direkt vergleichbar (D-17 misst neu).
- Rat des Advisors (Opus): Felder bei aktiv Pflicht, ein Akku für beide Seiten mit Kopplungstest, Einbruch nie
  negativ, Drehanteil einmal vor beiden Seiten und ohne sgn, Aus-Pfad wörtlich unverändert, Byte-Vergleich auch für
  „aktiv mit 0“, keine neuen Log-Spalten, bench.py nicht anfassen (Konflikt mit PR #148).
