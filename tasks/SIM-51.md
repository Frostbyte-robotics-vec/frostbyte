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
—

## Verlauf
<!-- je Sitzung eine Zeile anhängen: Datum · Person · was gemacht wurde · Commit -->
2026-11-30 · Claude (KI) · Ticket angelegt (Folge von SIM-49, ADR-052) · –
