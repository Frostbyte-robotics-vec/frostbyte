---
id: SIM-50
phase: "5"
titel: Fahrmodell näher an V5: Totzeit Motorbefehl, Encoder-/IMU-Auflösung, Links/Rechts-Asymmetrie, Akku-Einbruch, Drehschlupf
status: todo
owner:
branch:
depends: [SIM-49]
hw: nein
---

## Ziel
Das Fahrmodell (SIM-02, ADR-008) ist ideal: Spannung wirkt sofort, Encoder sind stufenlos, beide Seiten gleich, Akku
konstant, Drehen ohne Zusatzreibung. Genau diese Effekte bestimmen am echten Roboter den Restfehler eines Reglers.
Jeden Effekt als eigenen Schalter in `sim/drive.*` bzw. `sim/sensor_models.*` ergänzen, Werte in `sim/sim_params.json`
mit `"quelle": "schaetzung"`, **standardmäßig aus** (bestehende Logs byte-gleich, `cli_determinism`). Zufall nur über
eigene `Rng`-Ströme (Seed + Kennzahl).

## Fertig, wenn …
- Totzeit (ms) zwischen Steuertakt und wirksamer Spannung; Auflösung von Encoder/Tracking-Rad (Ticks) und IMU
- Asymmetrie links/rechts (kV-Faktor je Seite, je Lauf gezogen); Akku-Spannung sinkt mit Strom; Drehschlupf/-reibung
- Bremsmodus nach 0 V (coast/brake/hold wie `pros::v5::MotorBrake`): heute rollt der Roboter nach „done“ frei aus;
  SIM-49 misst dadurch beim Stacker turn_180 1,6° bei „done“, aber 2,9° in Ruhe. Klären, welchen Bremsmodus der Antrieb
  am Roboter hat (TODO(HW) in config/), und ob der MotionController nach done halten soll (dann ADR-017-Nachtrag)
- Je Effekt ein roter Test zuerst (Fixture-Parameter, keine Schätzwerte)
- Prüfstand (SIM-49) vorher/nachher mit allen Effekten an: Ergebnis im Ticket
- ADR-008-Nachtrag; Laptop-Tests, beide Roboter, `board.py validate` grün

## Kontext
ADR-052, ADR-008, ADR-010, sim/drive.*, sim/sensor_models.*. Echte Werte später aus SIM-08 (Systemidentifikation).

## Hardware-Prüfung
—

## Übergabe
—

## Verlauf
<!-- je Sitzung eine Zeile anhängen: Datum · Person · was gemacht wurde · Commit -->
2026-11-30 · Claude (KI) · Ticket angelegt (Folge von SIM-49, ADR-052) · –
