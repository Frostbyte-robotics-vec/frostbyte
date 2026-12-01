---
id: SIM-51
phase: "5"
titel: Robustheit im Prüfstand: Modellwerte streuen (kS, kV, kA, Spurbreite, Akku), Regler-Rangfolge über alle Varianten
status: in_progress
owner: Claude
branch: claude/intelligent-tesla-j13pyc
depends: [SIM-49]
hw: nein
---

## Ziel
Alle Fahrwerte in `sim/sim_params.json` sind Schätzungen bis SIM-08. Ein Regler, der nur bei den Nennwerten gewinnt,
verliert wahrscheinlich am echten Roboter. `tools/bench.py --perturb` erzeugt gestreute Kopien von sim_params.json
(z. B. ±30 % kS/kV/kA, ±5 % Spurbreite, Akku 11,5–12,8 V; Bereiche als Option), lässt jede Variante laufen und
berichtet je Regler den schlechtesten Fall und die Rangfolge. Kein C++ nötig (`--params`).

## Fertig, wenn …
- `--perturb` mit festem Seed reproduzierbar; Varianten und Bereiche stehen in bench.md
- Bericht: je Szenario Mittel/P95/Max über alle Varianten und die schlechteste Variante
- Tests zuerst (Streuung deterministisch, Bereiche eingehalten, Original unverändert)
- Laptop-Tests, beide Roboter, `board.py validate` grün

## Kontext
ADR-052, SIM-49, SIM-08.

## Hardware-Prüfung
—

## Übergabe
Stand: fertig, Branch claude/intelligent-tesla-j13pyc (gestapelt auf SIM-49/52/50). Kein PR (wartet auf den Menschen).
- `tools/bench.py --perturb N [--perturb-seed S] [--perturb-range …]`, Tests in `tools/test_bench.py` (PerturbTest:
  Bereiche, Reproduzierbarkeit, Original unverändert, schlechteste Variante, Rang). ADR-052-Nachtrag SIM-51.
- Offen: Robot-Build nicht geprüft (kein ARM-Toolchain); nur tools/ geändert.
Messung (Stacker, turn_45/90/180 + straight_24, 10 Läufe je Variante, nominal + 8 Varianten), „schlechteste Variante“ =
Anteil bestanden der schlechtesten Variante:
| Werte | Seed 1, --fehler | Seed 2, --fehler | Seed 2, ohne |
| --- | --- | --- | --- |
| kp 0,20 · tol 1,0 | 98 % / **92 %** | 96 % / **80 %** | 94 % / **88 %** |
| kp 0,15 · tol 1,0 | 95 % / 78 % | 92 % / 75 % | 94 % / 82 % |
| kp 0,10 · tol 1,0 | 88 % / 68 % | – | – |
| kp 0,15 · tol 1,5 (heute) | 69 % / 48 % | – | – |
Befund: turn_tol_deg 1,0 statt 1,5 ist eindeutig (heute im schlechtesten Fall 48 %). kp 0,20 liegt in allen drei
Prüfungen vor 0,15, aber nur 5–14 Punkte → Vorschlag für config/stacker.hpp: angular kp 0,20, turn_tol_deg 1,0; am
Roboter mit D-10 bestätigen. Nicht geändert (eigenes Ticket bzw. nach D-16, da Bremsen die Drehfehler verändert).
Am echten Roboter: nichts (nur Prüfstand).

## Verlauf
<!-- je Sitzung eine Zeile anhängen: Datum · Person · was gemacht wurde · Commit -->
2026-11-30 · Claude (KI) · Ticket angelegt (Folge von SIM-49, ADR-052) · –
2026-11-30 · Claude (KI) · --perturb, Robustheits-Sweep (2 Seeds, mit/ohne Fehlerquellen) · –
