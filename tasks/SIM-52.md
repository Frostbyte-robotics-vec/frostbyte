---
id: SIM-52
phase: "5"
titel: Reglerwerte in frostbyte_sim zur Laufzeit überschreiben (--gains); Gain-Sweep im Prüfstand
status: todo
owner:
branch:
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
—

## Verlauf
<!-- je Sitzung eine Zeile anhängen: Datum · Person · was gemacht wurde · Commit -->
2026-11-30 · Claude (KI) · Ticket angelegt (Folge von SIM-49, ADR-052) · –
