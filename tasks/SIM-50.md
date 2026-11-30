---
id: SIM-50
phase: "5"
titel: Fehlerquellen im Fahrmodell: Totzeit Motorbefehl, Encoder-/IMU-Auflösung, Links/Rechts-Asymmetrie (schaltbar)
status: in_progress
owner: Claude
branch: claude/intelligent-tesla-j13pyc
depends: [SIM-49]
hw: nein
---

## Ziel
Das Fahrmodell (SIM-02, ADR-008) ist ideal: Spannung wirkt sofort, Encoder sind stufenlos, beide Seiten gleich.
Genau diese Effekte bestimmen am echten Roboter den Restfehler eines Reglers. Ein Block
`roboter.<name>.fehlerquellen` in `sim/sim_params.json` (`"aktiv": false`, Werte `"quelle": "schaetzung"`) schaltet sie
zusammen; fehlt der Block oder ist er aus, ist alles wie vorher (Logs byte-gleich). `tools/bench.py --fehler` schaltet
ihn für einen Prüfstandslauf ein (Kopie der Parameter im Ausgabeordner). Zufall nur über eigene `Rng`-Ströme.
Abgespalten (Advisor, 30. Nov): Bremsmodus → D-16 (braucht Bremsbefehl vom Regler bis zur HAL, sonst bremst nur die
Simulation); Akku-Einbruch und Drehschlupf → SIM-53.

## Fertig, wenn …
- Totzeit (ms, Vielfaches von schritt_ms) zwischen Steuertakt und wirksamer Spannung; bei 0:00 wirkt trotzdem 0 V
- Auflösung von Encoder/Tracking-Rad (Zoll je Tick, auf die Summe gerundet, kein Driften) und IMU (Grad)
- Asymmetrie links/rechts (Spannungsfaktor je Seite, je Lauf gezogen, eigener Strom)
- Je Effekt ein roter Test zuerst (Fixture-Parameter, keine Schätzwerte); Fehlerquellen aus = byte-gleich
  (Skills-Routen, --demo, Antriebsprüfungen vorher/nachher; CLI-Test)
- Prüfstand (SIM-49) und Beispiel-Sweep (SIM-52) mit `--fehler`: Ergebnis im Ticket
- ADR-008-Nachtrag; Laptop-Tests, beide Roboter, `board.py validate` grün

## Kontext
ADR-052, ADR-008, ADR-010, sim/drive.*, sim/sensor_models.*. Echte Werte später aus SIM-08 (Systemidentifikation).

## Hardware-Prüfung
—

## Übergabe
Stand: fertig, Branch claude/intelligent-tesla-j13pyc (auf SIM-49/SIM-52 gestapelt). Kein PR (wartet auf den Menschen).
- C++: `sim/faults.{hpp,cpp}`, Auflösung in `sim/sensor_models.*`, `DriveModel::set_side_gain`, Totzeit in
  `sim/world.cpp`. Tests: `test/test_sim_faults.cpp` (9 Fälle; Totzeit bei 0:00 per Mutation geprüft: ohne die
  0-V-Zeile schlägt der Test fehl), `test/cli_faults.cmake` (Block fehlt = Block aus, byte-gleich; an = anders).
- Vorher/nachher mit `sim_params.json` (Block aus): Skills-Routen (3 Seeds), `--demo` (2), drive_straight/turns harsh
  (3): 16 Logs byte-gleich bis auf den Build-Hash in der Kopfzeile.
- `tools/bench.py --fehler` (Kopie der Parameter mit aktiv = true), Tests in `tools/test_bench.py` (FaultsTest).
- Offen: Robot-Build nicht geprüft (kein ARM-Toolchain); geändert sind nur sim/, test/, tools/ – nichts davon im Roboter.
Messung mit `--fehler` (20 Seeds, realistic), bestanden in Ruhe:
- Runner: alle 10 Szenarien 100 %. Stacker: Fahrten alle 100 %, aber turn_45 70 %, turn_90 0 %, turn_180 0 %
  (ohne Fehlerquellen 5 / 100 / 0 %). Totzeit + Auflösung treffen die Drehungen des schweren Stackers.
- Sweep (SIM-52-Beispiel) mit `--fehler`: Rang 1 kp 0,15 + turn_tol_deg 1,0 → 100 % in allen vier Szenarien
  (ohne Fehlerquellen 95 %). Heutige Werte (kp 0,15, tol 1,5): 42 %. **turn_tol_deg 1,0 ist in beiden Modellen die
  robuste Wahl** → Vorschlag für config/stacker.hpp, nach D-16 (Bremsen) und SIM-51 (Streuung) bestätigen.
Am echten Roboter: Totzeit (Befehl → Bewegung, z. B. per Log), Tracking-Rad-Durchmesser und Sensor (Auflösung) und
Unterschied der Seiten (gleiche Spannung → Kurve?) messen und in sim_params.json eintragen (SIM-08).

## Verlauf
<!-- je Sitzung eine Zeile anhängen: Datum · Person · was gemacht wurde · Commit -->
2026-11-30 · Claude (KI) · Ticket angelegt (Folge von SIM-49, ADR-052) · –
2026-11-30 · Claude (KI) · Fehlerquellen (Totzeit, Auflösung, Asymmetrie), bench --fehler, Messung, ADR-008-Nachtrag; Bremsen → D-16, Akku/Schlupf → SIM-53 · –
