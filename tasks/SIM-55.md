---
id: SIM-55
phase: "5"
titel: Beide Roboter 15 in und gleich ausgestattet (Teamentscheidung 13. Dez 2026): Footprint, Startposen, Parkposen, Simulation
status: in_progress
owner: Claude
branch: ticket/sim-55
depends: []
hw: nein
---

## Ziel
Teamentscheidung (Tim, 13. Dez 2026): **Beide Roboter sind 15 in groß und gleich.** Das Konzept "Stacker (24 in) und Runner (15 in)" entfällt.
Dieses Ticket ändert die **Größe und die Fähigkeiten** (Daten, Startposen, Tests, Regeln). Das Umbenennen von stacker/runner in neutrale Namen ist SIM-56.
Die 24 in der Regel SG2 (Grenze) bleiben unverändert: RuleGuard, test_rule_guard und die Regelnachweise nennen weiter 24 in als Obergrenze.

## Fertig, wenn …
- `footprint_in = 15.0` für beide Roboter (config), `umriss_in` in sim/sim_params.json für beide 15 x 15 (Quelle vermerken); alle Stellen, die 24 in als **Robotergröße** benutzen, sind angepasst (nicht die SG2-Regelgrenze)
- Beide Roboter haben dieselben Fähigkeiten in der Simulation: dieselben Mechanismen (Lift, Greifer, Toggle), derselbe Fahrmodell-Satz. Welcher Wertesatz (Spurbreite, kA, Profilgrenzen, Lifthöhe, Reichweite) gilt, ist Hardware-Annahme: der 15-in-Satz aus CAD-01 wird vorläufig für beide genommen, alle Abweichungen als TODO(HW) mit Begründung, kein Wert geraten
- Startposen beider Roboter neu berechnet für 15 in: Rücken an der Bande (SG1f), frei von Toggle und Goals (SG5 v2.2: Preload berührt nur den Roboter), in field/field.json, mit Test; Parkposen im Midfield: beide 15-in-Roboter passen in die Wertungsfläche (Test mit Midfield seite_in 30,79)
- Routen skills_*.route laufen mit den neuen Posen durch die Simulation, RuleGuard ohne Verstoß; Ausgaben der Simulation ändern sich absichtlich, betroffene Fixtures bewusst neu erzeugt und im PR benannt; gleicher Seed = byte-gleiches Ergebnis
- CLAUDE.md: Zeile "Zwei Roboter ... Stacker (24″) und Runner (15″)" und "Footprint 24″ × 24″ (SG2)" angepasst (Regelgrenze bleibt 24 in, Robotergröße 15 in); ADR in docs/decisions/
- Laptop-Tests, Format, tools-Tests, board.py validate grün

## Kontext
Seiten der Größe: config/stacker.hpp:23 (24.0), config/runner.hpp:23 (15.0), sim/sim_params.json roboter.*.umriss_in, test/test_field_json.cpp (seite[] und check_start), tools/viewer/robots.js, tools/bench.py, field/field.json (START_*, MIDFIELD_*). Nicht ändern: test/test_rule_guard.cpp, test/test_sim_rules.cpp (SG2-Grenze 24 in), Koordinaten 24.0 in Lokalisierungs- und Regler-Tests.
Offene Hardware-Fragen für den Menschen: Haben beide Roboter einen Lift und einen Greifer? Spurbreite, Räderzahl, Odometrie je Roboter? Funk: ein Roboter sendet, einer antwortet (Rollen bleiben).

## Hardware-Prüfung
—

## Übergabe
Software fertig, Branch ticket/sim-55. Footprint 15 in (config/stacker.hpp, sim_params roboter.stacker = runner-Satz CAD-01), START_STACKER (-64,5/12), MIDFIELD_S (-24/0), MIDFIELD_R (0/-24), Tests angepasst (test_field_json neu: 3 in Abstand der Startposen; test_sim_mechanism: kein Arm), ADR-063, CLAUDE.md.
Geprüft: unit 920, ctest 4/4, tools 254, viewer, Format, board validate; Skills-Lauf 3 Seeds: Score 86/78 wie vorher, 0 Regelverstöße.
Offen (Mensch): Haben beide Roboter Lift und Greifer? Spurbreite/Odometrie/Lifthöhe messen und in sim_params.json eintragen. Routen skills_*.route nicht umgeplant. Danach SIM-56 (Umbenennung).

## Verlauf
2026-12-13 · Claude · Ticket angelegt (Auftrag Tim) · –
2026-12-13 · Claude · Umsetzung, Tests grün, PR geöffnet · –
