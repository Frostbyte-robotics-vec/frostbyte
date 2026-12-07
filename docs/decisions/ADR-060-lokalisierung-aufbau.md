# ADR-060: Aufbau der Lokalisierung am Roboter aus config/

Status: angenommen (7. Dez 2026), Ticket D-30. Zuschnitt mit dem Advisor (Opus) abgestimmt: Geräte anlegen gehört hierher,
Port- und Messwerte bleiben bei den Hardware-Tickets (F-09, M-14, D-13, D-29).

## Kontext
Odometrie, GPS-Fusion und Partikelfilter lagen in lib/estimation, am Roboter wurde aber kein Gerät angelegt und der Filter
nie aufgerufen. Werte eintragen und flashen hätte nicht genügt.

## Entscheidung
- Welche Geräte angelegt werden, entscheidet `localization_ports()` (lib/, auf dem Laptop getestet) aus der Port-Tabelle
  nach Name **und** Geräteart. Offener Port = nicht angelegt. Antriebsmotoren nur mit gesetztem `drive_motor`
  (Getriebeeinsatz skaliert die Encoder, Bremsmodus ohne Standardwert).
- `src/localization_devices.hpp` hält die PROS-Geräte als `std::optional` und legt sie in `initialize()` an: kein `new`,
  nichts im Steuer-Task.
- `DistanceBank` liest je Takt einmal; Log (Log v2, unverändert) und Partikelfilter benutzen denselben Wert.
- Neue Geräteart `DeviceKind::distance`, vier Zeilen in der Port-Tabelle beider Roboter.
- Feldmaß: `config/field_size.hpp` mit einem Test gegen `feld_in` in field/field.json. Verworfen: erzeugter Header (der
  Roboter-Build ruft keine Laptop-Werkzeuge auf; für eine Zahl zu viel). Feldpunkte bleiben nur in field.json; sobald A-10
  eine erzeugte Tabelle bringt, kann das Maß dorthin wandern.

## Folgen
- `RobotSensors` besitzt die beiden Antriebsmotoren. Das spätere Fahr-Ticket benutzt diese Objekte weiter; ein zweiter
  `ProsMotor` auf demselben Port mit anderem Getriebe oder Bremsmodus würde die Einstellung überschreiben.
- `initialize()` blockiert je IMU etwa 2 s (Kalibrierung).
- Mit den heutigen offenen Werten ändert sich am Roboter nur: Distanz-Spalten bleiben leer, die Lokalisierung rechnet nicht.
- Nicht auf Hardware geprüft: IMU-Kalibrierung beim Start, GPS-Konvention, Rechenzeit des Filters.
