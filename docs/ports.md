# Port-Tabelle

Gerät, Port, Drehrichtung und Getriebeeinsatz beider Roboter (F-07). Die Werte stehen in `config/stacker.hpp` und `config/runner.hpp`
(`port_expect_table`); ein Test (`test/test_port_table.cpp`) prüft, dass Tabelle und config übereinstimmen, dass kein Port doppelt
vorkommt und dass keine Ports außerhalb von `config/` stehen.

**Stand 07.12.:** Am ersten verkabelten Roboter (Brain-Aufkleber „1“, gebaut mit `ROBOT=stacker`) sind Antrieb (4 Motoren je Seite, grün
laut Team) und Radio mit `port_check` bestätigt. Beim Runner stehen dieselben Werte als Plan (beide Roboter werden laut Team
identisch), dort **nicht** bestätigt. Alles andere steht auf `TODO(HW)`, geraten wird nichts. Die Verkabelung ist vorläufig.

Spalten: **Port** 1 bis 21 (`TODO(HW)` = offen). **Drehrichtung** ist die Richtung, in die der Motor mit positiver Spannung die
Mechanik bewegt (`Bewegung` in `port_check`); ein umgekehrter Motor steht in config/ mit negativem Port. **Getriebe** ist die
Patrone (rot 100 / grün 200 / blau 600 RPM). **Quelle** nennt, woher der Wert stammt (CAD, Bench-Test) oder was offen ist.

| Roboter | Gerät | Art | Port | Drehrichtung | Getriebe | Quelle |
|---|---|---|---|---|---|---|
| stacker | Antrieb L1 | Motor | 1 | positiv = Rad vorwaerts (Motor umgekehrt) | gruen (200) | Bench-Test 07.12. (F-09): Richtung bestätigt |
| stacker | Antrieb L2 | Motor | 2 | positiv = Rad vorwaerts (Motor umgekehrt) | gruen (200) | Bench-Test 07.12. (F-09): Richtung bestätigt |
| stacker | Antrieb L3 | Motor | 6 | positiv = Rad vorwaerts (Motor umgekehrt) | gruen (200) | Bench-Test 07.12. (F-09): Richtung bestätigt |
| stacker | Antrieb L4 | Motor | 7 | positiv = Rad vorwaerts | gruen (200) | Bench-Test 07.12. (F-09): Richtung bestätigt |
| stacker | Antrieb R1 | Motor | 11 | positiv = Rad vorwaerts | gruen (200) | Bench-Test 07.12. (F-09): Richtung bestätigt |
| stacker | Antrieb R2 | Motor | 12 | positiv = Rad vorwaerts (Motor umgekehrt) | gruen (200) | Bench-Test 07.12. (F-09): Richtung bestätigt |
| stacker | Antrieb R3 | Motor | 13 | positiv = Rad vorwaerts | gruen (200) | Bench-Test 07.12. (F-09): Richtung bestätigt |
| stacker | Antrieb R4 | Motor | 14 | positiv = Rad vorwaerts | gruen (200) | Bench-Test 07.12. (F-09): Richtung bestätigt |
| stacker | Radio | Radio | 21 | – | – | Scan 07.12. (F-09) |
| stacker | Track par | Rotation | TODO(HW) | – | – | offen (F-09): Tracking-Rad parallel (Odometrie) |
| stacker | Track quer | Rotation | TODO(HW) | – | – | offen (F-09): Tracking-Rad quer (Odometrie) |
| stacker | IMU | IMU | TODO(HW) | – | – | offen (F-09): Inertialsensor |
| stacker | GPS | GPS | TODO(HW) | – | – | offen (F-09): GPS-Sensor |
| stacker | Intake | Motor | TODO(HW) | positiv = Rollen einziehen | TODO(HW) | offen (F-09): Intake |
| stacker | Claw | Motor | TODO(HW) | positiv = Claw zu | TODO(HW) | offen (F-09): Greifer; Runner: Vorhandensein offen |
| stacker | Lift | Motor | TODO(HW) | positiv = Lift hoch | TODO(HW) | offen (F-09): Lift; Runner: Vorhandensein offen |
| stacker | Lift Sensor | Rotation | TODO(HW) | – | – | offen (F-09): Lift-Positionssensor (ADR-019: Rotation oder Motorencoder offen) |
| stacker | Dist vorn | Distanz | TODO(HW) | – | – | offen (F-09, D-29): Distanzsensor vorn; Wand-Reset und Partikelfilter |
| stacker | Dist hinten | Distanz | TODO(HW) | – | – | offen (F-09, D-29): Distanzsensor hinten; Wand-Reset und Partikelfilter |
| stacker | Dist links | Distanz | TODO(HW) | – | – | offen (F-09, D-29): Distanzsensor links; Wand-Reset und Partikelfilter |
| stacker | Dist rechts | Distanz | TODO(HW) | – | – | offen (F-09, D-29): Distanzsensor rechts; Wand-Reset und Partikelfilter |
| runner | Antrieb L1 | Motor | 1 | positiv = Rad vorwaerts (Motor umgekehrt) | gruen (200) | Angabe Team 07.12., Bench-Test offen (F-09) |
| runner | Antrieb L2 | Motor | 2 | positiv = Rad vorwaerts (Motor umgekehrt) | gruen (200) | Angabe Team 07.12., Bench-Test offen (F-09) |
| runner | Antrieb L3 | Motor | 6 | positiv = Rad vorwaerts (Motor umgekehrt) | gruen (200) | Angabe Team 07.12., Bench-Test offen (F-09) |
| runner | Antrieb L4 | Motor | 7 | positiv = Rad vorwaerts | gruen (200) | Angabe Team 07.12., Bench-Test offen (F-09) |
| runner | Antrieb R1 | Motor | 11 | positiv = Rad vorwaerts | gruen (200) | Angabe Team 07.12., Bench-Test offen (F-09) |
| runner | Antrieb R2 | Motor | 12 | positiv = Rad vorwaerts (Motor umgekehrt) | gruen (200) | Angabe Team 07.12., Bench-Test offen (F-09) |
| runner | Antrieb R3 | Motor | 13 | positiv = Rad vorwaerts | gruen (200) | Angabe Team 07.12., Bench-Test offen (F-09) |
| runner | Antrieb R4 | Motor | 14 | positiv = Rad vorwaerts | gruen (200) | Angabe Team 07.12., Bench-Test offen (F-09) |
| runner | Radio | Radio | 21 | – | – | Angabe Team 07.12., Bench-Test offen (F-09) |
| runner | Track par | Rotation | TODO(HW) | – | – | offen (F-09): Tracking-Rad parallel (Odometrie) |
| runner | Track quer | Rotation | TODO(HW) | – | – | offen (F-09): Tracking-Rad quer (Odometrie) |
| runner | IMU | IMU | TODO(HW) | – | – | offen (F-09): Inertialsensor |
| runner | GPS | GPS | TODO(HW) | – | – | offen (F-09): GPS-Sensor |
| runner | Intake | Motor | TODO(HW) | positiv = Rollen einziehen | TODO(HW) | offen (F-09): Intake |
| runner | Claw | Motor | TODO(HW) | positiv = Claw zu | TODO(HW) | offen (F-09): Greifer; Runner: Vorhandensein offen |
| runner | Dist vorn | Distanz | TODO(HW) | – | – | offen (F-09, D-29): Distanzsensor vorn; Wand-Reset und Partikelfilter |
| runner | Dist hinten | Distanz | TODO(HW) | – | – | offen (F-09, D-29): Distanzsensor hinten; Wand-Reset und Partikelfilter |
| runner | Dist links | Distanz | TODO(HW) | – | – | offen (F-09, D-29): Distanzsensor links; Wand-Reset und Partikelfilter |
| runner | Dist rechts | Distanz | TODO(HW) | – | – | offen (F-09, D-29): Distanzsensor rechts; Wand-Reset und Partikelfilter |

## Vorhandensein offen (nicht in config/)

Diese Geräte stehen nicht in `port_expect_table`, weil noch niemand entschieden hat, ob der Roboter sie hat. Sobald es feststeht,
kommt eine Zeile in die Tabelle oben und einen Eintrag in config/ (gleiche Reihenfolge nicht nötig, Namen müssen übereinstimmen).

- Runner: Lift und Lift-Sensor (config/runner.hpp: „Hat der Runner einen Lift?“)
- Beide: Arm für den RuleGuard (M-09) bzw. Toggle-Arm (Plan: ToggleArm, TGL-01 bis TGL-03)
- Zweite IMU („IMU 2“) und zweites Parallelrad („Track par 2“): Zeile in config/ und hier ergänzen, wenn verbaut
- Weitere Sensoren (Farbe, Optik): Sensorliste nach dem CAD-Review am 30. Nov
