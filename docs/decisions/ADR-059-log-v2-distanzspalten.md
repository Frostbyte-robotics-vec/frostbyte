# ADR-059: Log v2 – Distanzspalten hinter `event`

Status: angenommen (6. Dez 2026), Ticket D-27. Zuschnitt mit dem Advisor (Opus) abgestimmt.

## Kontext
Das Rauschen der Distanzsensoren (`sensoren.distanz.sigma_in`, heute Schätzung) lässt sich nur aus Roh-Messwerten im Stillstand
bestimmen. ADR-056 hatte nur das Ergebnis des Wand-Resets als Token ins Log gelegt.

## Entscheidung
- **Format v2**: vier neue Spalten `d_front_in, d_back_in, d_left_in, d_right_in` **am Ende, hinter `event`**. Nichts wird
  umbenannt oder umsortiert; eine v2-Zeile ohne die letzten vier Zellen ist byte-gleich zur v1-Zeile. Leere Zelle =
  nicht verbaut / ungültig / außer Reichweite. Die Zahl ist der Rohabstand des Sensors in Zoll, nicht auf die Roboterlage umgerechnet.
- **Leser** (`tools/log_plot.py`, `tools/viewer/logparse.js`, `tools/bench.py`, `tools/tuning_import.py`) nehmen v1 und v2; bei v1 sind die
  Distanzwerte leer. Eine unbekannte Version (v3 …) warnt (Viewer) bzw. wird abgelehnt (`log_plot.py`).
- **Simulation**: das Log liest nicht aus dem Modell des Wand-Resets, sondern aus einem zweiten `DistanceModel` mit eigenem
  Zufallsstrom (Salt im Seed). Sonst würde jede Logzeile den Strom des Wand-Resets verschieben, und die v1-Spalten (Pose, WALL-Token)
  änderten sich mit. Abgesichert durch `test/test_sim_log_v1_compat.cpp`: derselbe Lauf (Rauschen, Aussetzer, wall_reset, Seed 7) mit und ohne
Log-Messung (`SimConfig::log_distance`, nur Test-Schalter); alle v1-Zellen müssen zeilenweise gleich sein. Einmaliger Nachweis gegen
den Stand vor D-27 (Commit 8dc8b7e): FNV-1a über alle 3001 v1-Zeilen = 14956374067730006801, nach der Änderung identisch. Als
Dauertest taugt der Hash nicht (libm unterscheidet sich je Betriebssystem, CI läuft auf Linux).
- **Roboter**: `LogRecord::set_distance(seite, DistanceReading)` trägt die Messung des Steuertakts ein (kein zweites Lesen). Verdrahtung im
  Steuer-Task steht noch aus, bis die Sensoren verbaut sind (`config::sensors.distance_count = 0`); bis dahin bleiben die Zellen leer.
- Livesim im Browser schreibt v2 mit leeren Distanzzellen (keine Distanzsensoren).

## Folgen
Wand-Reset-Messungen und Log-Messungen sind verschiedene Ziehungen desselben Modells; am Roboter ist es derselbe Sensor. Das
Schätzen von `sigma_in` (tuning_import.py `modell`) wertet nur die Log-Spalten im Stillstand aus (ADR-054).
