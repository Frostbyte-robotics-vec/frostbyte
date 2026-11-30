---
id: SIM-52
phase: "5"
titel: Reglerwerte in frostbyte_sim zur Laufzeit überschreiben (--gains); Gain-Sweep im Prüfstand
status: in_progress
owner: Claude
branch: claude/intelligent-tesla-j13pyc
depends: [SIM-49]
hw: nein
---

## Ziel
Die PID-Werte stehen fest in `config/<roboter>.hpp`; zum Vergleichen müsste man jedes Mal neu bauen. `frostbyte_sim`
bekommt `--gains <datei>` (nur Simulation, kein neues Format ohne ADR-Nachtrag: dieselben Felder wie `PidGains` und
`MotionConfig`), `tools/bench.py --sweep` probiert ein Raster bzw. eine Liste von Werten durch und reiht sie
(Kriterium: P95 Gesamtfehler, Nebenbedingung Dauer). Ergebnis ist ein Vorschlag für config/, kein automatisches Ändern.

## Fertig, wenn …
- Ohne `--gains` byte-gleiche Logs wie vorher; mit `--gains` werden genau die angegebenen Felder ersetzt, Rest aus config/
- Unbekannte Felder/ungültige Werte: Fehler mit Meldung, kein stilles Ignorieren
- `bench.py --sweep` mit Ergebnis-Tabelle; Tests zuerst
- ADR-052-Nachtrag; Laptop-Tests, beide Roboter, `board.py validate` grün

## Kontext
ADR-052, ADR-017, ADR-020 (Tuning-Modus, gleiche Feldnamen), config/stacker.hpp, config/runner.hpp.

## Hardware-Prüfung
—

## Übergabe
Stand: fertig, Branch claude/intelligent-tesla-j13pyc (auf SIM-49 gestapelt; Sitzung darf nur auf diesen Branch pushen).
- C++: `sim/gains.{hpp,cpp}`, `frostbyte_sim --gains`; Tests `test/test_sim_gains.cpp` (5 Fälle) und
  `test/cli_gains.cmake` (leer = byte-gleich, geänderte Werte = andere Logs, Tippfehler = Exit ≠ 0).
- Python: `tools/bench.py --gains/--sweep`, Tests in `tools/test_bench.py` (SweepTest). ADR-052-Nachtrag.
- Offen: Robot-Build nicht geprüft (kein ARM-Toolchain im Container); geändert ist nur sim/ und test/, nichts davon
  geht in den Roboter-Build.
Beispiel-Sweep (Stacker, turn_45/90/180 + straight_24, 20 Seeds, realistic, ~40 s):
`--sweep "stacker.angular.kp=0.1,0.15,0.2;stacker.motion.turn_tol_deg=0.5,1.0,1.5"`
→ heute (kp 0,15, tol 1,5): 46 % bestanden; mit turn_tol_deg 1,0 (kp 0,1–0,2): 95 %; tol 0,5 dauert länger und ist bei
kp 0,1 schlechter (71 %). straight_24 bleibt bei allen ~80 % (P95 in Ruhe ≈ 3 cm) → Thema Ausrollen/Bremsen (SIM-50).
Mit Fehlerquellen (SIM-50, `--fehler`) bleibt turn_tol_deg 1,0 vorn (kp 0,15: 100 %), siehe Übergabe SIM-50.
Kein Wert in config/ geändert: erst SIM-50 (Bremsmodus) abwarten, dann neu sweepen und am Roboter bestätigen (D-10).
Am echten Roboter: nichts (nur Simulation).

## Verlauf
<!-- je Sitzung eine Zeile anhängen: Datum · Person · was gemacht wurde · Commit -->
2026-11-30 · Claude (KI) · Ticket angelegt (Folge von SIM-49, ADR-052) · –
2026-11-30 · Claude (KI) · --gains in frostbyte_sim, bench.py --sweep, Tests, ADR-052-Nachtrag, Beispiel-Sweep · –
