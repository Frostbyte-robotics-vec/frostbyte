# Log-Format v1 (Roboter und Simulation identisch)

Erste Zeile: `# frostbyte-log v1 robot=<stacker|runner> source=<robot|sim> seed=<n|-> build=<git-hash>`
Zweite Zeile: Spaltennamen. Danach eine Zeile alle 20 ms pro Roboter. Trennzeichen Komma, Dezimalpunkt `.`.
Leere Zelle = Wert nicht vorhanden. Spalten nie umbenennen oder umsortieren ohne neue Versionsnummer. Neue Ereignis-Token in der Spalte `event` (z. B. TUNE:…) sind keine Formatänderung, solange Spalten, Einheiten und bestehende Token unverändert bleiben; Leser müssen unbekannte Token ignorieren (Entscheidung 2. Nov 2026, D-06).

Der Funk-Link-Test (L-01) schreibt ein eigenes, kleines Protokoll `frostbyte-linklog v1`; es ist nicht dieses Format und steht in ADR-041.

| Spalte | Einheit | Bedeutung |
| --- | --- | --- |
| t_s | s | Matchzeit (0 … 60) |
| robot | – | stacker oder runner |
| x_in, y_in, h_deg | Zoll, Grad | Pose, die der Roboter benutzt: Odometrie, mit GPS-Fusion korrigiert (Ursprung Feldmitte, 0° = rote → blaue Station) |
| gx_in, gy_in, gh_deg, g_err_in | Zoll, Grad | GPS-Pose des Drehmittelpunkts (Einbaulage herausgerechnet, D-20) und Güte (leer, wenn keine) |
| tx_in, ty_in, th_deg | Zoll, Grad | wahre Pose (nur Simulation, am Roboter leer) |
| lift_deg, arm_deg, claw_in | Grad, Zoll | Ist-Werte der Mechanismen (arm_deg am Runner leer) |
| lift_set_deg, arm_set_deg | Grad | Sollwerte |
| cycle | Text | Zustand des Zyklus: BEREIT, AUFNEHMEN, GREIFEN, HEBEN, AM_GOAL, SETZEN, RUECKZUG, FEHLER |
| route_step | Text | aktueller Routenschritt, z. B. `12:cycle NEUTRAL_R1` |
| has_cup, has_pin, pin_yellow_up | 0/1 | Besitz und Ausrichtung |
| score | Punkte | laufender Punktestand (Simulation: Scorer; Roboter: Schätzung) |
| cpu_ms, batt_v, temp_max_c | ms, V, °C | Gesundheit |
| event | Text | Ereignisse dieses Takts, mit `;` getrennt: TIMEOUT:<zustand>, BLOCKED, COLLISION:<mit>, RULE:<regel>, PLACED:<goal>:<ebene>, TUNE:<schlüssel>=<wert> / TUNE:save / TUNE:revert (Tuning-Modus, nur am Testchassis; ADR-020), INTAKE:JAM / INTAKE:IMPULSE / INTAKE:ERROR_JAM / TIMEOUT:INTAKE (Stau der Intake-Rollen, Rückwärtsimpuls, Fehler jam, Lauf in sein Timeout; heute nur Simulation, SIM-31, ADR-037; der Roboter schreibt dieselben Token, sobald der Intake im Steuer-Task hängt, M-10), TOPPLED:<id> (Roboter hat ein stehendes Feldobjekt umgestoßen, einmal je Objekt; Simulation und Livesim, SIM-30, ADR-025), LOGDROP:<anzahl> (der Logger am Roboter hat vor dieser Zeile <anzahl> Zeilen verloren: Schlange voll oder Schreibfehler der SD-Karte; F-05, ADR-047), PHASE:AUTONOMOUS / PHASE:DRIVER (erste Zeile einer Phase am Roboter; t_s zählt ab Phasenbeginn; F-05), ODO:FALLBACK:<grund> (Odometrie wechselt endgültig auf die Antriebsencoder, einmal je Lauf; <grund> = PARALLEL_INVALID, PARALLEL_JUMP, PARALLEL_STALL, PERPENDICULAR_INVALID, PERPENDICULAR_JUMP, PERPENDICULAR_STALL oder IMU; D-18, ADR-053; Roboter, und Simulation mit sensoren.lokalisierung.aktiv, D-25), ODO:SUSPECT (Verdacht auf ein eingefrorenes IMU ist wirksam geworden: das IMU stand suspect_min_cycles Takte in Folge, während die Antriebsencoder eine Drehung zeigten; der Kurs kommt ab hier aus den Antriebsencodern, bis das IMU wieder mitdreht oder ODO:FALLBACK:IMU folgt; einmal je Folge, steht vor einem ODO:FALLBACK derselben Zeile; häufig ohne folgenden Rückfall = Schwellen bzw. Seitenungleichheit der Antriebsencoder prüfen; D-26, ADR-018-Nachtrag), GPS:ACCEPTED / GPS:OUTLIER / GPS:TOO_FAST / GPS:BAD_QUALITY (Ergebnis der GPS-Fusion hat sich seit der letzten Zeile geändert; Takte ohne Messung zählen nicht; eine Zeile mit gefüllten gx-Spalten hat das Ergebnis des zuletzt gemeldeten GPS-Tokens, diese Zeile eingeschlossen, so lässt sich der Anteil angenommener Messungen zurückrechnen; Roboter mit has_gps und Simulation mit fusion.aktiv, D-20, ADR-016), NOTE:<text> (Hinweis der Live-Handsteuerung im Browser, z. B. Ersatz-Startpose; build=live, ADR-025) |
