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
Stand: Prüfstand fertig und getestet (tools/bench.py, tools/test_bench.py, 13 Tests), auf Branch claude/intelligent-tesla-j13pyc.
Board-Claim nicht auf main gepusht (Sitzung darf nur auf ihren Branch pushen) – beim Merge mit übernehmen.
Aufruf: `python3 tools/bench.py --runs 20 [--noise harsh] [--robot stacker] [--scenarios turn_90,...] --out out/bench`
(~20 s für beide Roboter × 9 Szenarien × 20 Seeds).

Ausgangsmessung (config/ wie auf main, Seeds 1–20), gesamt Mittel/P95/Max:
- realistic: alle 18 Szenarien 100 % bestanden. Fahrten 0,3–1,1 cm Mittel, P95 ≤ 1,5 cm; Drehungen 0,06–1,63°.
- harsh: stacker straight_24 95 % (Max 2,05 cm), runner straight_79 85 % (P95 2,47 cm, dort Schätzfehler 1,8 cm P95).
Befund: Der Fehler ist fast nur **Regelung**, nicht Schätzung (realistic: Schätzung ~0,3 cm / ~0,05°). Der Regler meldet
„done“ am Rand der Toleranz: move_tol_in 0,5 in = 1,27 cm, turn_tol_deg 1,5° (Stacker turn_45/turn_180 ≈ 1,6° in jedem
Lauf, also systematisch, kein Rauschen). Größter Hebel für Präzision: Toleranzen enger + Regler, der sie ohne Pendeln
erreicht (D-15 Vorsteuerung/Profil, SIM-52 Gain-Sweep). Erst unter harsh wird die Schätzung (Runner 2 m) maßgeblich.

Nächster Schritt: /finish (PR). Danach SIM-52 (Gains zur Laufzeit) oder SIM-50 (Fahrmodell realistischer).
Am echten Roboter: nichts (nur Laptop-Werkzeug); absolute Zahlen gelten erst nach SIM-08.

## Verlauf
<!-- je Sitzung eine Zeile anhängen: Datum · Person · was gemacht wurde · Commit -->
2026-11-30 · Claude (KI) · Ticket angelegt (Wunsch: Regler-Prüfstand für präzise Autonomie), ADR-052 · –
2026-11-30 · Claude (KI) · tools/bench.py + Tests, Ausgangsmessung realistic/harsh · –
