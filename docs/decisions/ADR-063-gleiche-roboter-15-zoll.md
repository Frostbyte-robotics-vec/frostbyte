# ADR-063: Beide Roboter sind 15 in und gleich (SIM-55)

Status: angenommen (Teamentscheidung Tim, 13. Dez 2026). Ticket SIM-55; die Umbenennung folgt in SIM-56.

## Entscheidung
- Beide Roboter sind 15 in × 15 in. Das frühere Konzept "Stacker (24 in) und Runner (15 in)" mit verschiedenen Rollen entfällt.
- Die Regelgrenze SG2 (24 in) bleibt als **Obergrenze** im RuleGuard und in den Regeltests. Die Robotergröße ist 15 in.
- Beide Roboter haben dieselben Fähigkeiten (Lift, Greifer, Toggle setzen). Unterschiede nur dort, wo der Mensch sie nennt.

## Vorläufiger Wertesatz (Hardware-Annahme, nichts gemessen)
Der 15-in-Satz aus CAD-01 (Fusion) gilt für beide Roboter, bis gemessen ist: Umriss 14,88 × 14,77 in, Spurbreite 11,57 in, kA 0,035, Profilgrenzen 33,9 in/s, 70 in/s², 320 grad/s, 800 grad/s²,
Masse 10 lb, Lift 8 bis 32 in (Oberkante), Greifer, **kein Schwenkarm**. Der frühere Stacker-Satz (17,5 in Umriss, Spur 14 in, Arm, Lift bis 44 in) ist entfallen.
TODO(HW): Haben beide Roboter einen Lift und einen Greifer? Spurbreite, Räder, Odometrie, Lifthöhe je Roboter messen. Die Funkrollen (einer sendet, einer antwortet) bleiben verschieden.

## Geänderte Daten
- sim/sim_params.json: `roboter.stacker` ist jetzt gleich `roboter.runner`.
- field/field.json: START_STACKER von (−59, 0) nach (−64,5, 12), Rücken an der Bande (SG1f), mindestens 3 in Abstand zu Toggle und Goals; MIDFIELD_S (−24, 0) und MIDFIELD_R (0, −24), damit ein 15-in-Roboter deutlich im Midfield steht (Wertungsfläche seite_in 30,79).
- config/stacker.hpp: footprint 15, Spurbreite und Bewegungsprofil wie Runner. Tests entsprechend.

## Folgen
- Skills-Läufe in der Simulation: Punktzahl unverändert (86 Median, 3 Seeds), keine Regelverstöße. Die Pfade der Routen wurden nicht umgeplant; ob ein 15-in-Roboter alle Stellen erreicht, zeigt erst die Reichweitenmessung (M-11 entfiel mit F-20; Messwerte kommen als Zahlen in sim_params.json).
- Die Namen stacker/runner bleiben bis SIM-56.
