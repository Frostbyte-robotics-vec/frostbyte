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
**PR #143 (Entwurf, tivonlim89), Branch ticket/sim-54: nicht neu anfangen.** KI-Review 2026-12-06: Empfehlung ändern.
- Offen (Mensch): Lesart der 34,05 in (31,55 / 30,8 / 34,05) durch Messung am Feld oder VEX-Q&A (DOC-03).
- Review-Punkte erledigt (geprüft 2026-12-08, Kopf d14cfac): Test mit Fixture-Wert, Kommentar in sim/game.hpp ohne festen Wert,
  Hinweis in tasks/SIM-33.md, `branch` hier eingetragen. Kein owner/claim: das Ticket ist blocked. Probe-Merge mit main: ctest, Format, validate grün.
**Blockiert (6. Dez 2026, DAVIDCOPCOP/Claude, /auto):** wartet auf die Entscheidung des Menschen zur Lesart der 34,05 in (Messung am Feld oder Q&A).
Neu aus DOC-04: Die Zeichnung „Tape Line Specifications“ ist in v2.2 unverändert (gleiche Bilddatei, Alternativtext „The diagonal tape segment is dimensioned at 34.05 in“);
das Glossar sagt „Midfield … bounded by the inner edges of the white tape line square“. Fertiger Q&A-Post dazu: tasks/DOC-03.md, Post 5. Danach Status todo und PR #143 weiterführen.
Stand: Software fertig, Branch ticket/sim-54, **PR #143 (Entwurf, nicht mergen, bis die Lesart der 34,05 in entschieden ist)**. **Offen (Mensch):** Messung am echten Feld, siehe unten. Die Entscheidung Bandmitte/Innenkante ist als Annahme umgesetzt, nicht bestätigt.
- field/field.json midfield: `seite_in` 31,55 (vorher 48) = Kante der **Wertungsfläche** (Innenkante des Bands, SC6); neu `kante_bandmitte_in` 34,05 (Zeichnung S. 108), `band_in` 2,5, `quelle` mit der Annahme.
  Annahme: die 34,05 in gelten zwischen den Bandmitten (die Zeichnung bezieht sich auf die Bandmitte), Innenkante = 34,05 − 2,5. Andere Lesarten: 30,8 (Kachel-Kreuzungen 33,3 − 2,5) oder 34,05 (schon Innenkante).
  `seite_in` blieb als Schlüssel und Wert der Wertungsfläche, damit sim/game.cpp, der Viewer (zeichnet den Umriss) und die Tests ohne Umbenennung weiterlaufen; livesim.js liest den Block nicht (Parität unberührt).
- Tests zuerst: `field.json: Midfield-Kante folgt aus der Bemaßung der Zeichnung minus Bandbreite` (rot mit 48) und `Midfield aus field/field.json: Spitze der Raute bei etwa 22 in` (ein Runner bei y = −30 zählte vorher noch, jetzt nicht). 677 C++-Tests grün, einschließlich des bestehenden Parkposen-Tests.
- Skills-Routen, 20 Seeds, `--field` mit der alten field.json gegen die neue: Punktestand identisch (66/71/76/81/86, Mittel 78,75), also zählen beide Roboter weiter als im Midfield (2 × 8 Punkte).
- **Aber knapp:** Eindringtiefe der geparkten Roboter in die Raute (wahre Pose bei 60 s, Minimum / Mittel über 20 Seeds): Runner 0,82 / 1,52 in, Stacker 1,74 / 2,45 in (Stacker-Umriss 17,5 in aus sim_params.json ist eine Schätzung);
  bei Kante 30,8 in: Runner 0,44 / 1,14. Mit der Feldtoleranz ±1 in (T5) und Odometriefehler ist `MIDFIELD_R` (0 / −28) zu flach: Vorschlag für A-09 und den Menschen, die Pose etwa 2 in tiefer (y ≈ −26). Nicht geändert, die Posen gehören A-09 und dem Menschen.
- SIM-33 (blockiert, DAVIDCOPCOP) nennt 34,05 „Diagonale“ und das Midfield dort als Quadrat/Raute mit „Diagonale 34.05“: nach der Zeichnung ist 34,05 die Kante. Dort nicht geändert (anderer Besitzer), bitte beim Wiederaufnehmen korrigieren.
- Robot-Build nicht geprüft (kein ARM-Toolchain); geändert sind nur field/field.json, sim/game.hpp (Kommentar), test/, docs/.
Am echten Roboter: Raute am Feld nachmessen (Maßband: Kante zwischen den Bandmitten, Bandbreite, Abstand Spitze zur Feldmitte), Wert in field.json eintragen; danach `MIDFIELD_R` prüfen.

## Verlauf
<!-- je Sitzung eine Zeile anhängen: Datum · Person · was gemacht wurde · Commit -->
2026-11-30 · Claude (KI) · Ticket angelegt (Befund aus dem vollständigen Lesen des Game Manual v2.1) · –
2026-12-01 · Claude (KI) · Midfield-Kante 31,55 statt 48 (Annahme Bandmitte), Tests zuerst, Skills vorher/nachher, Eindringtiefe gemessen, Doku · –
2026-12-06 · arjanssen (Claude) · KI-Review PR #143: Empfehlung ändern, Punkte in der Übergabe · –
2026-12-06 · DAVIDCOPCOP (Claude) · Status blocked: Lesart der 34,05 in nur durch Menschen (Messung/Q&A, DOC-03 Post 5); Befund aus v2.2 in der Übergabe · –
2026-12-08 · arjanssen (Claude) · Review-Punkte PR #143 nachgeprüft und abgehakt, branch eingetragen · –
