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
In Arbeit.

## Verlauf
<!-- je Sitzung eine Zeile anhängen: Datum · Person · was gemacht wurde · Commit -->
2026-11-30 · Claude (KI) · Ticket angelegt (Wunsch: Regler-Prüfstand für präzise Autonomie), ADR-052 · –
