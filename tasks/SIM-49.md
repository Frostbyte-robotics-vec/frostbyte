---
id: SIM-49
phase: "5"
titel: Regler-Prüfstand tools/bench.py: Standard-Manöver × Seeds, Fehler getrennt (gesamt/Regelung/Schätzung), Bericht
status: in_progress
owner: Claude
branch: claude/intelligent-tesla-j13pyc
depends: [D-07, SIM-48]
hw: nein
---

## Ziel
Wunsch des Teams: Regler (PID und später andere) in der Simulation vergleichen, um Skills vollständig autonom mit
kleinem, vorhersagbarem Fehler zu fahren. D-07 prüft nur einen Lauf mit einer Zahl. Dieses Ticket baut den
Prüfstand: feste Standard-Manöver (geradeaus 12/24/48/79 in, drehen 45/90/180°, schräg anfahren, kleiner Querversatz)
für beide Roboter, je N Seeds, Messung am Ende der Bewegung, Fehler getrennt nach gesamt / Regelung / Schätzung.
Entscheidung und Kennzahlen: ADR-052.

## Fertig, wenn …
- `python3 tools/bench.py --runs 20` läuft für beide Roboter durch und schreibt `bench.csv` + `bench.md`
- Kennzahlen je Lauf: Fehler gesamt/Regelung/Schätzung, Dauer, Überschwingen, Querversatz, Timeout; je Szenario Mittel, P95, Max, Anteil bestanden
- Tests zuerst (`tools/test_bench.py`): Kennzahlen aus handgebauten Logs (keine Schätzwerte aus sim_params.json), Szenario-/Feld-Erzeugung
- Ausgangsmessung (aktuelle PID-Werte aus config/, Rauschen realistic und harsh) als Übergabe im Ticket
- Laptop-Tests, beide Roboter, `board.py validate`, Format grün

## Kontext
ADR-052, ADR-017, D-07 (`tools/drive_check.py`), SIM-48, docs/log_format.md.

## Hardware-Prüfung
—

## Übergabe
Stand: Prüfstand fertig und getestet (tools/bench.py, tools/test_bench.py, 18 Tests), Branch claude/intelligent-tesla-j13pyc.
Board-Claim nicht auf main gepusht (Sitzung darf nur auf ihren Branch pushen) – kommt mit dem Merge.
Offen aus „Fertig, wenn …“: **Robot-Build nicht geprüft** (kein ARM-Toolchain im Container); es ändert sich kein C++.
Aufruf: `python3 tools/bench.py --runs 20 [--noise harsh] [--robot stacker] [--scenarios turn_90,...] --out out/bench`
(~25 s für beide Roboter × 10 Szenarien × 20 Seeds). Kein PR geöffnet (wartet auf den Menschen).

Ausgangsmessung (config/ wie auf main, Seeds 1–20). Bestanden = Fehler **in Ruhe** (0,5 s nach done) ≤ 2 cm / 2°.
- realistic: Runner alle 10 Szenarien 100 %. Stacker: turn_45 5 %, turn_180 0 %, straight_24 80 %, Rest 100 %.
- harsh: Stacker turn_45 20 %, turn_180 15 %, straight_24 70 %; Runner straight_79 90 %, square_48x5 80 %.
Befunde:
1. Einzelbewegung ab korrekter Pose: Fehler bei „done“ ist fast nur Regelung (Schätzung ~0,3 cm / ~0,05°); der Regler
   meldet done am Rand der Toleranz (move_tol_in 0,5 in = 1,27 cm, turn_tol_deg 1,5°), systematisch, kein Rauschen.
2. Nach done gibt der Controller 0 V und der Roboter rollt aus: Stacker turn_180 1,6° → 2,9° in Ruhe, turn_45 1,6° → 2,3°.
   Das Ausrollen ist beim schweren Stacker der größte Einzelfehler. Die Sim kennt keinen Bremsmodus → SIM-50 ergänzt.
3. Kette square_48x5 (20 Fahrten, ~50 s): Schätzfehler bleibt mit GPS-Fusion klein (realistic ≤ 0,9 cm, harsh Runner
   P95 1,8 cm). Gilt nur, solange die Sensorwerte (Schätzungen) stimmen.
Nächster Schritt: Mensch entscheidet Reihenfolge SIM-52 (Gains zur Laufzeit) / SIM-50 (Bremsmodus, Totzeit …) / D-15.
Am echten Roboter: Bremsmodus des Antriebs prüfen (coast/brake/hold) und nach einer Drehung den Winkel in Ruhe messen.

## Verlauf
<!-- je Sitzung eine Zeile anhängen: Datum · Person · was gemacht wurde · Commit -->
2026-11-30 · Claude (KI) · Ticket angelegt (Wunsch: Regler-Prüfstand für präzise Autonomie), ADR-052 · –
2026-11-30 · Claude (KI) · tools/bench.py + Tests, Ausgangsmessung realistic/harsh · –
2026-11-30 · Claude (KI) · Messung in Ruhe, Ketten-Szenario square_48x5, Befund Ausrollen → SIM-50 · –
