---
id: SIM-53
phase: "5"
titel: Fahrmodell: Akku-Spannung sinkt mit Strom, Drehschlupf/-reibung (schaltbar wie SIM-50)
status: in_progress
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
Stand: fertig, Branch ticket/sim-53. Entscheidung und Messung: ADR-008 Nachtrag SIM-53.
- `DriveModel::set_battery_sag` (ein Akku, Momentanspannung als Strommaß) und `set_turn_friction` (Gegenspannung auf
  den Drehanteil, geradeaus exakt unverändert); Felder `akku_einbruch_V_pro_V`, `dreh_reibung_V` im Block
  fehlerquellen, Pflicht bei aktiv (Fixtures 0, sim_params.json Schätzung 0,05 / 0,5). Tests in test/test_sim_faults.cpp.
- Byte-gleich: aus, --demo und aktiv mit neuen Feldern 0 gegen die Logs vor SIM-53.
- Prüfstand --fehler vorher → nachher (Fehler in Ruhe / bestanden): Geraden unverändert; Stacker turn_90 2,69° / 0 % →
  0,06° / 100 %, turn_180 2,44° / 0 % → 0,61° / 90 %; Runner turn_180 1,41° → 0,40°. Drehungen dauern länger
  (Stacker turn_180 1,5 → 2,8 s). Nachrechnen: `python3 tools/bench.py --robot stacker --runs 10 --fehler` (vorher: main).
- Offen: Robot-Build lokal nicht prüfbar (keine ARM-Toolchain), nur sim/ und test/ geändert; CI baut beide Roboter.

Am echten Roboter: Akkuspannung bei einem Vollgas-Start loggen (ergibt akku_einbruch_V_pro_V); bei gleicher Spannung
Radtempo bei Punktdrehung gegen geradeaus vergleichen (ergibt dreh_reibung_V); beides in sim_params.json (SIM-08).

## Verlauf
<!-- je Sitzung eine Zeile anhängen: Datum · Person · was gemacht wurde · Commit -->
2026-11-30 · Claude (KI) · Ticket angelegt (aus SIM-50 abgespalten) · –
2026-12-06 · arjanssen (Claude) · Akku-Einbruch, Drehreibung, Prüfstand vorher/nachher, ADR-008-Nachtrag · –
