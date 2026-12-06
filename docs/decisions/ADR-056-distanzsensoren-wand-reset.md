# ADR-056: Distanzsensoren – HAL-Schnittstelle und Wand-Reset

Status: angenommen (6. Dez 2026), Ticket D-21. Zuschnitt mit dem Advisor (Opus) abgestimmt: reine Funktion für die Wandrechnung
in lib/estimation, Abtasten/Median ebenfalls in lib/ (der Sim-Executor ist nur Adapter, damit A-10 am Roboter dasselbe tut),
Ergebnis als Token statt neuer Log-Spalten, Distanzspalten mit Log v2 als eigenes Ticket (hängt an D-23).

## Kontext
Vier Distanzsensoren (vorn, hinten, links, rechts) sollen den Abstand zu den Feldwänden messen. Erster Nutzen: Wand-Reset in
der Route (Koordinate quer zur Wand neu), später Partikelfilter (D-22).

## Entscheidung
**HAL** `hal/interface/distance.hpp`: `DistanceSensor::read()` → `DistanceReading {valid, distance_in, confidence}`,
`connected()`. Zoll wie überall intern; `confidence` 0…63 oder −1, wenn das Gerät keine liefert. `hal/pros/pros_devices.hpp`
`ProsDistance`: `pros::Distance::get()` in mm, 9999 = kein Objekt → ungültig, `PROS_ERR` → ungültig; Konfidenz nur über
200 mm (PROS liefert sie darunter nicht; Werte laut include/pros/distance.hpp). Die Einbaulage rechnet nicht die HAL heraus,
sondern `lib/estimation/wall_reset.hpp` (wie beim GPS, ADR-016-Nachtrag).

**Wand-Rechnung** `wall_fix(pose, DistanceMount, reading, half_field_in, WallResetParams)`: Sensorlage aus der Pose
(Einbaulage x vorn / y links / Blickwinkel), Strahl gegen alle vier Wandlinien, nächster Treffer = erwartete Wand. Neue
Koordinate quer zu dieser Wand: Sensor = Wand − Messung · Richtungsanteil, Mitte = Sensor − Einbauversatz. Heading und die
Koordinate längs der Wand bleiben. Ablehnung (eigener Grund, je einzeln getestet): ungültig, Konfidenz zu klein, außerhalb
der Reichweite, Winkel zur Wandnormale zu groß, Ecke (zweitnächste Wand weniger als `corner_margin_in` weiter), Sprung größer
als `max_jump_in` (so zeigt sich ein Objekt oder Roboter im Weg: die Messung ist zu kurz).

**Feldgröße** aus field/field.json (`feld_in` / 2). Heute 144 in nominal; die Innenweite des echten Felds legt SIM-33 fest
(Metall 140,5″ gegen Portable 140,4″). 144 statt 140,5 sind ≈ 1,75 in je Seite, und dieser Fehler geht direkt in den Reset ein.
Vor dem Event klären (Memory/DOC-02).

**Log**: Token `WALL:ACCEPTED:<X|Y>:<sprung_in>` / `WALL:REJECTED:<grund>` (Werte im Token wie `TUNE:<k>=<v>`). Keine neuen
Spalten, deshalb keine neue Log-Version.

**Pose übernehmen** `Localization::apply_wall_fix(fix)`: verschiebt die benutzte Pose auf einer Achse um den Sprung. Dafür
`set_pose` in TrackingOdometry und FallbackOdometry (nur Pose; Bezugswerte und Rückfall bleiben, sonst gäbe es im nächsten Takt
einen Sprung bzw. ein verlorenes ODO:FALLBACK) und `GpsFusion::follow` (Pose = Odometrie + bisherige Korrektur, sofort). So
wirkt der Reset sofort auf `pose()`, und das GPS-Tor misst ab dann gegen die neue Pose (Test mit has_gps).

**Routen-Befehl** `wall_reset <front|back|left|right> [timeout=] [on_timeout=]` (docs/route_format.md). `RouteOp::wall_reset`
steht am Ende der enum (übrige Werte bleiben). Standard-Timeout `RoutePlayerConfig::wall_reset_s` (config/ 1,0 s). Ablauf in
`lib/estimation/wall_reset_step.hpp` (`WallResetStep`): je Takt ein Messwert, ungültige übersprungen; bei `samples` gültigen
(config/ 5) entscheidet `wall_fix` einmal über den Median; beim Timeout mit dem, was da ist (keiner: INVALID). Ohne verbauten
Sensor (Gerät fehlt oder Einbaulage NaN) sofort `NO_SENSOR`, ohne gestartete Lokalisierung `NO_LOCALIZATION`. Abgelehnt =
Schritt gescheitert (on_timeout greift wie sonst), Pose unverändert. Der Sim-Executor ist nur ein Adapter
(`WallResetHook` in sim/route_runner.hpp); der Roboter-Executor (A-10) soll dieselbe Klasse benutzen (Hinweis in tasks/A-10.md).

**config/** je Roboter `distance` (DistanceConfig): vier Einbaulagen NaN (TODO(HW)), Schwellen als Startwerte (Reichweite
2…78 in, 15°, Sprung 4 in, Ecke 6 in, Konfidenz 30, Median aus 5). `sensors.distance_count` 0…4 (`sensors_supported`).

## Simulation
`sim/distance_model.{hpp,cpp}`: Strahl vom Sensor (wahre Pose + Einbaulage) gegen Wände (`feld_in` aus field.json), stehende
Feldobjekte (Kreise) und den anderen Roboter (Rechteck aus seiner wahren Pose); Rauschen, Aussetzer, Reichweite aus
`sensoren.distanz` (eigener Block, schaetzung, aktiv false), eigener Zufallsstrom (Kennzahl 9). Nicht gemessene Einbaulagen in
config/ ersetzt die Simulation durch ihre Modellwerte (`sim_distance_config`, wie bei D-25). Der Zufall wird je Messung in
gleicher Menge gezogen, unabhängig von der Geometrie.

## Nachweise
- Byte-gleich: Lokalisierung an, main gegen Branch, 20 Skills-Läufe + `--demo --seed 1` + `bench.py --lokalisierung --runs 3`
  → 175 CSV ab Zeile 2 identisch (distanz.aktiv false, keine Route mit wall_reset).
- Simulation: Stacker vor der unteren Wand → `WALL:ACCEPTED:Y:…`; Runner im Strahl → `WALL:REJECTED:JUMP`, Pose unverändert.
- Eine Messung mit Skills-Routen gibt es noch nicht: keine Route benutzt wall_reset (Routen-Tickets, wenn die Sensoren verbaut
  sind).

## Folgen
- D-27: Distanzspalten im Log (v2) und Schätzer für das Distanz-Rauschen in tools/tuning_import.py (hängt an D-23).
- LogRecord::event am Roboter (96 Zeichen) reicht für die längste Token-Kombination plus `WALL:REJECTED:NO_LOCALIZATION` nicht
  (A-10 beachten).
- Feldmaß (SIM-33) vor dem Event klären, sonst liegt jeder Wand-Reset um ≈1,75 in daneben.
- Am Roboter kommt `feld_in` heute nicht in den Build (route2cpp exportiert nur Routen, config/ hat kein Feldmaß). A-10 muss
  dafür einen Weg schaffen (z. B. Export aus field.json), keine Zahl von Hand eintragen.
- Das Sensormodell kennt Wände, stehende Cups/Pins und den anderen Roboter, aber keine Loader, Toggles oder Goals. Ein Toggle
  steht laut field.json ≈0,5 in vor der Wand: trifft ihn der Strahl, liegt der Fehler unter max_jump_in und der Reset würde
  still um diesen Abstand falsch angenommen. Deshalb wall_reset nicht vor Loadern oder Toggles (route_format.md).

