# ADR-057: Wahlweise zwei Parallelräder (3 Tracking-Räder) – ParallelPair

Status: angenommen (6. Dez 2026), Ticket D-28. Rat des Advisors (Opus) vor dem ersten Code: virtuelles Rad bei y_mid statt bei
y = 0 (dann ist das Paar ein reiner Mittelwert ohne Drehung, ein IMU-Sprung kommt nicht als Radsprung an), jedes Rad vor dem
Mitteln mit der vorhandenen Prüfung kontrollieren (Lehre aus D-19), keinen weiteren Positions-Bool in `complete()`.

## Kontext
Heute: ein Parallelrad, ein Querrad, IMU (ADR-018, ADR-053). Wahrscheinlich bekommt ein Roboter drei Tracking-Räder (zwei
Parallelräder links/rechts + Querrad), der andere zwei. Beides soll per config/ gehen, ohne Codeänderung.

## Entscheidung
- `SensorSuite.parallel_count` (1 oder 2), `localization.parallel2 = {enabled = parallel_count == 2, y_in}`,
  `scale.parallel2_sign`. Geprüft nur mit zwei Rädern (Lage endlich und verschieden von Rad 1); mit einem Rad unverändert.
- `lib/estimation/parallel_pair.hpp` (`ParallelPair`) vor der FallbackOdometry. Ein Rad bei y misst fwd − dθ·y; der Mittelwert
  zweier Räder ist, was ein Rad bei y_mid = (y1 + y2)/2 misst. Die FallbackOdometry rechnet deshalb mit einem Parallelrad bei
  y_mid und bleibt sonst unverändert (Prüfung, Rückfall, Token wie bisher).
- Prüfung je Rad: `lib/estimation/wheel_check.hpp`, aus `FallbackOdometry::check` herausgezogen (Verhalten gleich: alte Tests
  grün, Byte-Gleich-Vergleich). Erwartung fwd_enc − dθ_enc·y. Ungültig, Sprung, eingefroren → Rad scheidet bis reset aus;
  Verdachtstakte (steht, Encoder fahren) nehmen es schon aus dem Mittel.
- Ein Rad allein: Zuwachs d_k + dθ·(y_k − y_mid). dθ von der IMU, außer sie weicht in diesem Takt um mehr als `jump_deg` von
  den Encodern ab (dann Encoder; im selben Takt meldet die Odometrie darunter ODO:FALLBACK:IMU).
- Beide weg → Summe ungültig → FallbackOdometry fällt wie bisher auf die Antriebsencoder zurück (ODO:FALLBACK:PARALLEL_…).
- Log: Token `ODO:SINGLE:PARALLEL<1|2>_<INVALID|JUMP|STALL>`, eigener Platz in Localization, vor ODO:FALLBACK. Keine Spalten,
  keine neue Log-Version. tools/tuning_import.py sperrt nur Logs mit `ODO:FALLBACK`, nicht mit `ODO:SINGLE`.
- `LocalizationDevices::complete(const SensorSuite&)` (benannt) statt eines weiteren Bool-Parameters; src/main.cpp benutzt es.
- Beide Roboter bleiben auf `parallel_count = 1`: welcher drei Räder bekommt, entscheidet die Hardware (TODO(HW)).

## Simulation
`sensoren.lokalisierung.parallel2 {aktiv, y_in}` (schaetzung). `aktiv` schaltet in der Simulation parallel_count = 2 ein und aus
(unabhängig von config/), die Lage gilt nur, solange config/ NaN hat. Eigener Zufallsstrom (Kennzahl 10), Ausfall
`ausfall.sensor = parallel2`.

## Folgen
- Am Roboter mit drei Rädern: `parallel_count = 2`, `parallel2.y_in`, `parallel2_sign`, Port (D-13). Hardware-Prüfung im Ticket.
- Mit D-19 (#155) und D-21 (#156) kollidieren `sensors_supported`, config/, localization.hpp und `complete()`; Ergebnis des
  Probe-Merges steht im PR.
