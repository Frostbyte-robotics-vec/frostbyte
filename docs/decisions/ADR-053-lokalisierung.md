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
