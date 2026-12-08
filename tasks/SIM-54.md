---
id: SIM-54
phase: "5"
titel: Midfield-Größe: Kantenlänge 34,05 in statt 48 in (Zeichnung S. 108), Simulation und Parkposen prüfen
status: in_progress
owner: arjanssen
branch: ticket/sim-54
depends: []
hw: nein
---

## Ziel
Beim vollständigen Lesen des Game Manual v2.1 gefunden (docs/rules_vexu_skills.md, 6.2): Die Bemaßung 34,05 in (864,8 mm) in der Zeichnung Tape Line Specifications (S. 108) liegt entlang einer
**Kante** der um 45° gedrehten Midfield-Raute (grobe Nachmessung am Bild: etwa 33 in), die Diagonale ist etwa 48,15 in. field/field.json (midfield.seite_in = 48) und sim/game.cpp
(Box mit Kantenlänge side_in, 45° gedreht) benutzen 48 als **Kante**: die Ecken lägen 33,9 in von der Mitte statt 24,1 in, die Fläche ist etwa doppelt so groß. Das macht
"Roboter im Midfield" (8 Punkte je Roboter, SC6) und die Parkposen MIDFIELD_S/MIDFIELD_R zu großzügig. SIM-33 (blockiert, DAVIDCOPCOP) nennt 34,05 "Diagonale"; das stimmt nach der Zeichnung nicht.
Nicht in SIM-33 ändern, solange es dort in Arbeit ist: Hinweis dort an den Besitzer geben.

## Fertig, wenn …
- Entscheidung mit Mensch: ob 34,05 in zwischen den Bandmitten oder den Außenkanten gemessen ist (SC6 zählt die **Innenkante** des 2,5 in breiten Bands, Zeichnung S. 108); daraus die Kantenlänge (oder Ecken-Abstand) der Wertungsfläche; Quelle mit Seite in field.json
- Roter Test zuerst (Fixture-Werte, nicht die Platzhalter): Mittelpunkt, Ecken und eine Teilüberlappung gegen die Raute
- field.json und sim/game.cpp angepasst (Feldname bleibt oder wird eindeutig, z. B. kante_in); test_field_json.cpp (Midfield-Parkposen, Zeile mit seite_in / sqrt(2)) angepasst
- Parkposen MIDFIELD_S/R weiterhin teilweise im Midfield, sonst Posen anpassen (Mensch, A-09); Skills-Routen vorher/nachher
- Laptop-Tests, beide Roboter, `board.py validate` grün

## Kontext
docs/rules_vexu_skills.md (Abschnitt 6.2), SIM-33, A-13, A-09, field/field.json, sim/game.cpp, sim/scorer.*.

## Hardware-Prüfung
Am echten Feld die Kantenlänge und die Lage der Raute messen (Maßband) und mit der Zeichnung vergleichen.

## Übergabe
**Stand 8. Dez 2026 (arjanssen/Claude): Software fertig, PR #143, Messung am echten Feld steht aus (needs_hw).**
- Entscheidung des Menschen (2026-12-08): vorerst der kleinste Wert. Die Bandmitte liegt auf den Kachel-Kreuzungen (vom Menschen bestätigt), also
  `kante_bandmitte_in` 33,29 und `seite_in` 30,79 (minus 2,5 Band). Die Bemaßung 34,05 passt nicht genau dazu. Kein Q&A-Post dazu (DOC-03).
- Skills-Routen, 20 Seeds, 31,55 gegen 30,79: Punktestand gleich (Mittel 78,75), beide Roboter zählen. Eindringtiefe Minimum / Mittel:
  Runner 0,84 / 1,49 in (vorher 1,37 / 1,99), Stacker 2,28 / 2,84 in (vorher 2,82 / 3,35). Roboterumrisse sind Schätzung bzw. CAD.
- Offen (Mensch, A-09): `MIDFIELD_R` ist bei ±1 in Feldtoleranz knapp, eine etwa 2 in tiefere Pose wäre sicherer. Nicht geändert.
- Testen: Befehle aus CLAUDE.md; Midfield-Test in test/test_field_json.cpp.
- Am echten Feld: Abstand Feldmitte → Spitze der Innenkante messen (erwartet etwa 21,8 in), Bandbreite; Wert in field.json eintragen, `MIDFIELD_R` prüfen.

## Verlauf
<!-- je Sitzung eine Zeile anhängen: Datum · Person · was gemacht wurde · Commit -->
2026-11-30 · Claude (KI) · Ticket angelegt (Befund aus dem vollständigen Lesen des Game Manual v2.1) · –
2026-12-01 · Claude (KI) · Midfield-Kante 31,55 statt 48 (Annahme Bandmitte), Tests zuerst, Skills vorher/nachher, Eindringtiefe gemessen, Doku · –
2026-12-06 · arjanssen (Claude) · KI-Review PR #143: Empfehlung ändern, Punkte in der Übergabe · –
2026-12-06 · DAVIDCOPCOP (Claude) · Status blocked: Lesart der 34,05 in nur durch Menschen (Messung/Q&A, DOC-03 Post 5); Befund aus v2.2 in der Übergabe · –
2026-12-08 · arjanssen (Claude) · Review-Punkte PR #143 nachgeprüft und abgehakt, branch eingetragen · –
2026-12-08 · arjanssen (Claude) · übernommen; kleinster Wert 30,79 nach Entscheidung des Menschen, Test zuerst, Sim vorher/nachher · –
