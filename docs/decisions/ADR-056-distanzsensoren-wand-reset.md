# ADR-056: Distanzsensoren – HAL-Schnittstelle und Wand-Reset

Status: in Arbeit (6. Dez 2026), Ticket D-21. Zuschnitt mit dem Advisor (Opus) abgestimmt: reine Funktion für die Wandrechnung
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
