---
id: SIM-56
phase: "5"
titel: Namen stacker/runner durch neutrale Namen robot_a/robot_b ersetzen (Konzept "gleiche Roboter")
status: in_progress
owner: Claude
branch: ticket/sim-56
depends: [SIM-55]
hw: nein
---

## Ziel
Teamentscheidung (Tim, 13. Dez 2026): Die zwei Roboter sind gleich, es gibt keine Rollen Stacker und Runner. Nach SIM-55 (Größe, Fähigkeiten) werden die **Namen** ersetzt: `robot_a` und `robot_b`.
Rein mechanisch, kein Verhalten ändert sich außer den Namen.

## Fertig, wenn …
- config/stacker.hpp und config/runner.hpp heißen config/robot_a.hpp und config/robot_b.hpp (gemeinsame Teile in config/robot.hpp); ADR in docs/decisions/ mit den Namen und Gründen
- sim: `--stacker/--runner` werden `--robot-a/--robot-b` (alte Namen für eine Übergangszeit mit Warnung oder ohne, Entscheidung im ADR), sim_params.json `roboter.robot_a/robot_b`, field.json `owner`, Routen `routes/skills_robot_a.route`, `skills_robot_b.route`, Posen `START_ROBOT_A/START_ROBOT_B`
- Logformat: kommen die Namen im Log vor, neue Versionsnummer in docs/log_format.md (CLAUDE.md-Regel); sonst keine Änderung; Fixtures (livesim_reference.csv) bewusst neu erzeugt
- tools (bench.py, sim_report.py, viewer), Tests, Docs, CLAUDE.md umbenannt; keine Treffer mehr für "stacker"/"runner" außer in Historie (ADRs, Verlauf) und einem Hinweis im ADR
- Laptop-Tests, Format, tools- und viewer-Tests, board.py validate grün; gleicher Seed = byte-gleich (bis auf die Namen)

## Kontext
Etwa 269 Dateien nennen die Namen. Vor dem Start offene Branches/PRs prüfen (Konflikte mit Teammitgliedern). SIM-55 muss gemergt sein.

## Hardware-Prüfung
—

## Übergabe
Fertig umgesetzt auf ticket/sim-56 (gestapelt auf SIM-55, PR #176): Umbenennung in 163 Dateien, CLI --robot-a/--robot-b ohne Übergang, Log v3, ADR-064. Tests: unit 920, ctest 4, tools 254, viewer 27, Format, board validate grün. Merge-Reihenfolge: erst SIM-55, dann SIM-56.

## Verlauf
2026-12-13 · Claude · Ticket angelegt (Auftrag Tim) · –
2026-12-13 · Claude · Umbenennung, Log v3, ADR-064, PR geöffnet · review
