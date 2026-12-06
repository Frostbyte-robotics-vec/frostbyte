# ADR-054: Zweite IMU – Mittelung, Widerspruch, Rückfall auf eine IMU (ImuPair)

Status: angenommen (6. Dez 2026), Ticket D-19. Rat des Advisors (Opus) vor dem ersten Code: Heading aus Zuwächsen statt aus
gemittelten Absolutwerten (Umbruch ±180°, kein Sprung beim Umschalten); je IMU ein Wächter aus der vorhandenen DriveOdometry statt
einer zweiten Erkennung; ein Fehler einer IMU darf nicht als halber Sprung bis zur FallbackOdometry durchsickern; Plausibilität
gegen einen Anker statt seit dem Reset; mit einer IMU ImuPair ganz umgehen (byte-gleich); Token statt neuer Log-Spalten.

## Kontext
Beide Roboter fahren mit zwei Tracking-Rädern (parallel, quer) und einer IMU (ADR-018, ADR-053). Ob eine zweite IMU verbaut wird,
entscheidet die Hardware; der Code soll beides können. Mit `imu_count = 1` muss alles bleiben wie vorher.

## Entscheidung
`lib/estimation/imu_pair.hpp` (`ImuPair`), vor der FallbackOdometry in `Localization` (nur mit `imu2.enabled`):
- **Heading aus Zuwächsen**, Nullpunkt beim Reset = IMU 1 (IMU 2 mit eigenem Einbau-Nullpunkt). Solange beide gut sind, ist der
  Zuwachs der Mittelwert der beiden Zuwächse; die Summe ist dann der Mittelwert der Headings. Jeder Zuwachs ist schon gewickelt,
  der Umbruch bei ±180° spielt keine Rolle. Beim Umschalten auf eine IMU springt das Heading nicht (nur ihre Zuwächse zählen weiter).
- **Je IMU ein Wächter** (`DriveOdometry` mit denselben Schwellen wie die Odometrie, `odometry.drive`): ungültig, Sprung,
  eingefroren gegen die Antriebsencoder. Der Takt, der den Fehler zeigt, und Verdachtstakte (eingefroren?) nehmen nur die andere
  IMU. Sonst sähe die FallbackOdometry darunter einen halben Sprung bzw. eine halb so schnelle Drehung und fiele selbst zurück –
  dann wäre die zweite IMU wertlos.
- **Widerspruch**: |Abstand| der IMUs (Einbau-Nullpunkt herausgerechnet) > `imu2.disagree_deg` (config/, Startwert 4°). Welche
  bleibt, entscheidet die Drehung seit dem **Anker** (letzter Takt mit |Abstand| ≤ disagree_deg/2) im Vergleich mit der
  Encoder-Drehung seit demselben Takt. Gleichstand: IMU 1 bleibt.
- **Abweichung vom Fertig-Kriterium** („gegen die Drehung aus den Tracking-Rädern“): Referenz sind die Antriebsencoder. Mit einem
  Parallel- und einem Querrad käme die Drehung nur aus dem Querrad (Δquer ≈ dθ · perpendicular_x_in, bei Tankantrieb wenig
  Seitenschlupf). Dagegen spricht: der Hebelarm ist nicht gemessen (NaN in config/) und klein (Simulation −2 in), eine kleine
  Drehung gibt dort kaum Weg; das Parallelrad sitzt beim Stacker auf y = 0 und sieht keine Drehung. Die Antriebsencoder sind
  immer da (die Wächter brauchen sie ohnehin), und der Anker fängt ihren Skalierungsfehler ab. Seit dem Anker statt seit dem Reset,
  weil die Encoder-Drehung über ein Match durch Schlupf und Skalierungsfehler weiter wegläuft als die Schwelle (Test „gegen den
  Anker, nicht seit dem Reset“: Encoder 5 % zu kurz). Rat des Advisors (Opus) beim Review: diese Begründung, nicht „nicht trennbar“.
- **Endgültig bis reset**, wie der Rückfall der Odometrie (ADR-018). Fallen beide im selben Takt aus, gibt es kein IMU:SINGLE;
  das Heading ist ungültig und die FallbackOdometry meldet `ODO:FALLBACK:IMU`.
- **Log: Token `IMU:SINGLE:IMU<1|2>_<INVALID|JUMP|FROZEN|DRIFT>`**, eigener Platz in Localization (`pending_imu_event()`), in
  der Logzeile vor `ODO:FALLBACK`. Keine neuen Spalten: neue Spalten änderten die Spaltenzeile auch mit einer IMU, das widerspräche
  „bei 1 IMU byte-gleich“. Nach der D-06-Regel ist ein neues Token keine Formatänderung (log_format.md bleibt v1).
  Das Fertig-Kriterium nennt neue Spalten; bewusst nicht umgesetzt, Begründung hier.
- **config/**: `sensors.imu_count` (1 oder 2, `sensors_supported()`), `localization.imu2 = {enabled = imu_count == 2,
  disagree_deg}`, `scale.imu2_sign` (0 = nicht gemessen). Geprüft nur mit zweiter IMU, `ready()` mit einer IMU unverändert.
  Beide Roboter bleiben auf `imu_count = 1` (Hardware-Entscheidung).
- **Mit einer IMU** wird ImuPair nicht aufgerufen; das Heading geht unverändert durch (`h0 + wrap(h − h0)` wäre nicht bit-gleich).

## Simulation
`sensoren.lokalisierung.imu2 {aktiv, drift_deg_pro_min, sigma_deg}` (schaetzung, wie die erste IMU). `aktiv` schaltet in der
Simulation die zweite IMU ein (wie `fusion.aktiv` das GPS), die Schwelle kommt aus config/. Eigener Zufallsstrom (Kennzahl 8 der
Lokalisierung); ein zweites `ImuModel` mit dem Seed des Roboters wäre derselbe Strom wie IMU 1. `ausfall.sensor` kennt `imu2`.

## Messung (Schätzwerte, keine Wahrheit)
Byte-gleich: mit `lokalisierung.aktiv = true` auf main (vor D-19) und auf dem Branch je 20 Skills-Läufe, `--demo --seed 1`,
`tools/bench.py --lokalisierung --runs 3`: 175 CSV ab Zeile 2 identisch.

20 Skills-Läufe, Lokalisierung an, größter Fehler über den Lauf (Position / Heading):

| Fall | Stacker | Runner | Token |
| --- | --- | --- | --- |
| 1 IMU | 1,40 in / 2,96° | 4,48 in / 6,75° | – |
| 2 IMUs | 1,02 in / 1,84° | 2,61 in / 4,09° | – (kein Fehlalarm) |
| 2 IMUs, IMU 2 ab 20 s weg | 1,04 in / 2,28° | 2,79 in / 4,74° | IMU:SINGLE:IMU2_INVALID je Lauf 1× |
| 2 IMUs, IMU 1 ab 20 s weg | 1,08 in / 1,85° | 3,62 in / 5,59° | IMU:SINGLE:IMU1_INVALID je Lauf 1× |

## Folgen
- Am Roboter: zweite IMU verbauen → `imu_count = 2`, Port in `LocalizationDevices.imu2` (D-13), `imu2_sign` bestimmen, Schwelle
  aus Logs beider IMUs (D-24). Kabel ziehen → IMU:SINGLE, kein ODO:FALLBACK.
- Skalierungsfehler zwischen den IMUs kennt das Sim-Modell nicht (nur Drift); die 4° sind an der Drift bemessen und „kein
  Fehlalarm“ gilt nur für das Modell. 0,1 % Unterschied ergeben nach 10 Umdrehungen schon 3,6°. Die Hardware-Prüfung (10
  Drehungen) misst genau das; danach die Schwelle neu setzen (D-24).
- Simulation: `imu2.enabled` folgt nur `lokalisierung.imu2.aktiv` (auch wenn config/ später zwei IMUs hat), Vorzeichen neutral.
- Eine IMU, die zurückkommt, bleibt bis zum nächsten Lauf draußen (einfach, wie ADR-018). Wiederaufnahme wäre ein eigenes Ticket.
