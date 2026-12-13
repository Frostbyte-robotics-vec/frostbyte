# ADR-064: Namen robot_a und robot_b statt stacker und runner (SIM-56)

Status: angenommen (Folge von ADR-063, Teamentscheidung Tim, 13. Dez 2026). Ticket SIM-56.

## Entscheidung
- Die zwei gleichen Roboter heißen überall `robot_a` und `robot_b` (Dateien, Konfiguration, Routen, Posen, Tests, Tools, Viewer, Docs).
  Konstanten: `START_ROBOT_A/B`, `MIDFIELD_A/B` (vorher _S/_R), Klassen `RobotA/RobotB`, Routen `routes/skills_robot_a.route`, `skills_robot_b.route`.
- CLI: `--robot-a` und `--robot-b`. **Keine Übergangszeit**: die alten Flags `--stacker/--runner` gibt es nicht mehr (Repo ist nur Simulation, keine fremden Aufrufer; ein Fehler bei alten Skripten ist gewollt und eindeutig).
- Logformat **v3**: nur die Werte der Spalte `robot` ändern sich (`robot_a|robot_b`). Leser nehmen v1 bis v3 an (alte Logs bleiben lesbar).
- Geschützt blieb `RouteRunner` (sim/route_runner.*): das ist der Routen-Ausführer, kein Roboter-Rolle.
- Historie (ADRs, tasks/, docs/ref) behält die alten Namen.

## Prüfung
- Gleicher Seed: Simulationsausgabe der 3 Seeds ist nach Ersetzen der Namen byte-gleich zu SIM-55 (vor dem v3-Wechsel der Kopfzeile).
- Fixtures bewusst neu erzeugt: livesim_reference.csv (Namen + Version), Beispiel-CSVs mit Namen.
- Offen (unverändert aus ADR-063): TODO(HW) Fähigkeiten und Maße je Roboter; Funkrollen bleiben verschieden.
