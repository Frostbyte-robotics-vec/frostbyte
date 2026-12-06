---
id: SIM-53
phase: "5"
titel: Fahrmodell: Akku-Spannung sinkt mit Strom, Drehschlupf/-reibung (schaltbar wie SIM-50)
status: review
owner: arjanssen
branch: ticket/sim-53
depends: [SIM-50]
hw: nein
---

## Ziel
Aus SIM-50 abgespalten. Zwei weitere Effekte im Block `roboter.<name>.fehlerquellen`: Akku-Innenwiderstand (Spannung
sinkt bei hohem Strom, z. B. beim Anfahren beider Seiten) und Zusatzreibung beim Drehen am Ort (Reifen schrubben,
Drehungen werden langsamer als die Kennlinie sagt). Aus = byte-gleich wie in SIM-50.

## Fertig, wenn …
- Roter Test je Effekt (Fixture-Parameter); aus = byte-gleich
- Werte als schaetzung; echte aus SIM-08 (Systemidentifikation)
- Prüfstand mit `--fehler` vorher/nachher im Ticket; ADR-008-Nachtrag
- Laptop-Tests, beide Roboter, `board.py validate` grün

## Kontext
ADR-052, ADR-008, SIM-50, sim/drive.*, `motoren.v5` in sim_params.json.

## Hardware-Prüfung
—

## Übergabe
—

## Verlauf
<!-- je Sitzung eine Zeile anhängen: Datum · Person · was gemacht wurde · Commit -->
2026-11-30 · Claude (KI) · Ticket angelegt (aus SIM-50 abgespalten) · –
2026-12-06 · arjanssen (Claude) · PR #149 geöffnet, CI grün (beide Roboter), Status review · –
