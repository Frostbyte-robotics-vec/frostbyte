# Regeln und Spielfeld für Autonomous Coding Skills (VEX U) – Zusammenfassung des Game Manual v2.1, abgeglichen mit v2.2

Quelle: Game Manual 2026–2027 **Version 2.1** (8. Okt 2026), das vollständige 134-seitige PDF „V5 Full Manual v2.1“ vom Menschen.
Seitenzahlen = gedruckte Seitenzahl in diesem PDF. Eigene Worte, Regelnummern in Klammern. Von der KI gelesen und zusammengefasst
(30. Nov 2026), **Bestätigung durch einen Menschen offen**. Verbindlich sind das Manual und das offizielle Q&A (S. 16–17), nicht diese Datei.

**Stand der Regeln:** Nächste Versionen laut Manual: **2.2 am 3. Dez 2026** (gültig ab 10. Dez), 3.0 am 28. Jan 2027, 4.0 am 25. Mär 2027
(S. 14–15). Q&A-Antworten gelten sofort und gehen dem Manual vor. Nach jeder Version diese Datei gegen die Änderungsliste am Anfang des Manuals prüfen.

**Abgleich mit v2.2 (6. Dez 2026, DOC-04):** v2.2 erschien am 3. Dez 2026 und gilt ab **10. Dez 2026** (Tabelle „Game Manual Updates“,
https://manuals.vex.com/v5/override/v2.2/introduction/). An Wertung, Größe, Besitz und den Skills-Regeln (RSC1–RSC5, VURS1–VURS3) ändert sich nichts;
die wenigen Änderungen stehen in Abschnitt 10. Seitenzahlen in dieser Datei beziehen sich weiter auf das v2.1-PDF.

**Nicht im PDF / nicht geprüft:** Section 7 (VEX AI) steht nur im Inhaltsverzeichnis, der Text fehlt im PDF; für VEX U nicht nötig.
Die Maßzeichnungen in Appendix A sind Bilder; die Zahlen unten stammen aus den Zeichnungen (S. 102–113), nicht aus Text.
Die Abbildungen zum Stapeln (SC2, SC3) habe ich nicht im Detail geprüft. Das Q&A-System war beim ersten Lesen nicht erreichbar; durchsucht am 6. Dez 2026 (Abschnitt 8).

## 1. Unser Lauf in einem Absatz
Ein Autonomous Coding Skills Match dauert **60 s ohne Fahrer** (S. 51, Glossar S. 120). In VEX U fahren **beide Roboter** (VURS2, S. 88),
beide starten auf der roten Seite (VURS3), jeder mit **einem rot/gelben Pin als Preload**. Gewertet wird die Summe aus Pin-Hälften,
gesetzten Toggles (nur indirekt, über gelbe Pins) und Robotern im Midfield (RSC3). Der Event-Rang ist die **Summe aus dem besten
Autonomous-Lauf und dem besten Driving-Lauf** (T22, S. 82); jedes Team hat **3 Autonomous- und 3 Driving-Läufe** (T20, S. 82).

## 2. Aufbau des Skills-Matches (VEX U)
| Punkt | Regel | Quelle |
| --- | --- | --- |
| Dauer | 60 s, nur Autonomous, kein Driver Controlled | RSC2, Glossar „Match“ (S. 51, 120) |
| Roboter | beide, ein Team | VURS2 (S. 88) |
| Startgröße | ein Roboter höchstens 24″ × 24″ × 24″, der andere höchstens 15″ × 15″ × 15″ (die 18″ aus R3/SG1a gelten nicht) | VUR1b/c (S. 90), VUG1 |
| Startpose | rote Seite, ruhend, nur der eigene Preload berührt, kein Goal/Loader/Load Zone/Toggle, kein anderer Roboter, **nicht dasselbe Quadrant wie der andere Roboter**, Kontakt mit Kacheln und Wand auf der eigenen Seite der Autonomous Line | SG1, VURS3 (S. 29–30, 88) |
| Preload | je Roboter ein rot/gelber Pin; der Preload darf kein Goal, keinen Loader, keine Load Zone und keinen Toggle berühren (v2.2: „any“ statt „any other“) | VURS3, SG5 (S. 32) |
| Match Loads | 4 rot/gelbe Pins, 6 blau/gelbe Pins, 10 Cups beginnen außerhalb des Felds | VURS1 (S. 88) |
| Goals | zu Beginn leer | RSC4c (S. 52); **Widerspruch zu VEX-U-Feldaufbau, siehe Frage 2** |
| GPS | der GPS-Code-Streifen ist am Feld installiert | RSC4a, VEX-U-Feldaufbau (S. 52, 86) |
| Bewegung | Roboter dürfen sich frei im Feld bewegen | RSC2f (S. 52) |
| Objekte aus dem Feld | kein Regelverstoß, nicht zurückgelegt | RSC1a (S. 51) |
| Fahrer | alle in der roten Alliance Station, bis zu 3 je Roboter; keine Kommunikationsgeräte | RSC2b, GG1 (S. 41, 51) |
| Mensch und Roboter | im Autonomous kein Eingriff, auch nicht indirekt (Controller, Sensor auslösen, Funk trennen) | GG12 (S. 46) |
| Match Loads einwerfen | durch die Loader der roten Seite, **jederzeit** im Skills-Match, von Hand durch Oben oder Hinten; entnommen werden sie nur unten und nur vom Roboter. Q&A 3196: gilt ausdrücklich auch im Autonomous Coding Skills Match | RSC2d/e, SG11 (S. 36, 51–52), [Q&A 3196](https://events.vex.com/V5RC/2026-2027/QA/3196) |
| Alliance-Goals | in Skills dürfen Roboter an **allen** Goals Pins und Cups setzen und entfernen; **SG9 und SG10 gelten im Skills-Match nicht** (also auch die blauen Allianz-Goals nutzbar) | RSC2e, [Q&A 3270](https://events.vex.com/V5RC/2026-2027/QA/3270) (15. Okt 2026) |
| Endgame | SG12 (Endgame-Regeln im Midfield) gilt im Skills-Match nicht, es gibt kein Endgame | RSC1, [Q&A 3242](https://events.vex.com/V5RC/2026-2027/QA/3242) |
| Matchende | Wertung 5 s nach dem Ende oder wenn alles ruht; was sich dann noch bewegt, zählt im ungünstigeren Zustand; Bewegung nach 0:00 zählt nicht; wer die 5 s gezielt ausnutzt, bekommt eine Minor Violation (SC1c) | SC1 (S. 23–24) |
| Vorzeitiges Ende | „Skills Stop Time“ nur nach Anmeldung vor dem Match; dann gilt die 5-s-Frist **nicht** | RSC5 (S. 53–54) |

## 3. Wertung (RSC3, SC2–SC6)
| Posten | Punkte | Bedingung |
| --- | --- | --- |
| sichtbare rote Pin-Hälfte | 5 | nur in einem **roten** Quadranten oder im Midfield-Goal |
| sichtbare blaue Pin-Hälfte | 5 | nur in einem **blauen** Quadranten oder im Midfield-Goal |
| sichtbare gelbe Pin-Hälfte | 10 | nur wenn **Owned** (unten) |
| Roboter am Ende (teilweise) im Midfield | 8 je Roboter, bis 16 | SC6; zählt, was bei der Wertung im Midfield steht |

- **Placed (SC2):** Ein Pin ist Placed, wenn er (teilweise) in einem Goal steckt oder in einem Cup, der selbst in einem Placed Pin steckt, und
  **jede Goal- bzw. Cup-Hälfte höchstens eine Pin-Hälfte** enthält. Ein Cup ist Placed, wenn er (teilweise) in einem Placed Pin steckt.
  „Nested“ heißt: eine Pin-Hälfte durchstößt die Ebene der Öffnung. Roboterkontakt ist egal, solange nichts anderes verletzt wird (SG6).
- **Sichtbar (SC3):** Eine Hälfte zählt, solange sie nicht im Goal oder in der **undurchsichtigen** Cup-Hälfte steckt.
- **Toggle gesetzt (SC4):** voll eingerastet (eine Fläche parallel zur Halterung) und **kein Roboter berührt ihn**; sonst gilt er als neutral (gelb).
- **Owned (SC5, RSC3a.iii):** gelbe Hälften in einem Quadranten-Goal gehören dem, dessen Farbe der **Toggle dieses Quadranten** zeigt, und zählen im
  Skills-Match nur, wenn die Toggle-Farbe der Farbe des Quadranten entspricht (gelb in rotem Quadranten bei blauem Toggle = 0). Im Midfield-Goal
  genügt **ein Roboter im Midfield**.
- **Midfield (SC6):** „zumindest teilweise“; jeder Teil des Roboters im Volumen (unendlich hoch) zählt.
- **Quadranten (Fig. Q-1, S. 124):** vier Dreiecke, getrennt durch die Diagonalen: **Red 1 = links** (Seite der roten Alliance Station), **Red 2 = unten**,
  **Blue 1 = rechts**, **Blue 2 = oben**. Jedes Dreieck hat 2 Goals und 1 Toggle. In Skills zählen rote Pins also in Red 1 und Red 2,
  blaue Pins in Blue 1 und Blue 2 (mit passend gesetztem Toggle sind dort auch gelbe Hälften 10 Punkte wert).
- Handrechnungen dazu: `docs/rules_scoring.md`. Rechnerisch trägt ein Stapel aus n Pins und n−1 Cups genau n sichtbare Hälften (das Goal versteckt eine,
  jeder Cup versteckt eine); die Cup-Ausrichtung (welche Hälfte undurchsichtig oben liegt) entscheidet, welche Hälfte fehlt (ADR-024, offen).

## 4. Was Roboter und Software einhalten müssen
| Thema | Regel |
| --- | --- |
| Größe im Match | **nie größer als 24″ × 24″** in der Fläche (SG2), **nie höher als 50″** (SG3); Teams müssen zeigen können, dass auch Schwenken und Heben das einhalten (S. 30–31) |
| Besitz | höchstens **1 Pin und 1 Cup** gleichzeitig; ein Roboter darüber stoppt alles außer Abbauen, darf nichts anfassen und nicht für das Midfield zählen (SG6, S. 32). „Besitz“ heißt: der Roboter bewegt das Objekt in alle Richtungen mit (Glossar, S. 123); Schieben zählt nicht |
| Teile | nichts absichtlich ablegen oder verlieren (GG8), nicht am Feld festhaken (GG9), nicht ganz aus dem Feld fahren (S4: Disablement) |
| Programm | Competition Template, muss Enable/Disable der Feldsteuerung befolgen (R9, S. 61); VEXos ≥ 1.1.5, keine Beta (R8) |
| Brain und Funk | je Roboter genau **ein V5 Brain** und mindestens ein V5 Radio (VUR10). **Funk zwischen den Robotern ist erlaubt**, aber nur mit legalen V5 Brains und Radios, kein Bluetooth, WLAN oder anderes (VUR10b, S. 96) |
| Motoren | beliebig viele V5-Smart-Motoren 11 W/5,5 W, sonst keine (VUR11); die 55-W-Grenze für den Antrieb gilt nicht (S. 96) |
| Sensoren und Prozessoren | frei verfügbar, aber an die externen Ports des Brains anschließen, nicht direkt an VEX-Motoren oder Magnetventile, Strom nur vom Brain oder einem zusätzlichen Akku unter 13 V (VUR12, S. 96–97) |
| **Odometrie-Räder** | **fertige Odometrie-Pods sind verboten** (VUR13b, S. 97). Selbst gefertigte Teile sind erlaubt, brauchen aber **Konstruktionszeichnungen mit mehreren Ansichten**, vollständig vom Team entworfen und gefertigt (VUR7, S. 95). Das betrifft die Tracking-Räder von Stacker und Runner (M-14) |
| Fertigung | 3D-Druck, Fräsen, Biegen, Schweißen erlaubt (VUR3), nur aus zulässigem Rohmaterial (VUR4/5), nichts, was splittert (Acryl, Glasfaser, Carbonfaser-Platte) oder flüssig ist (VUR6) |
| Dekoration | nichts, das den Sensoren Rückmeldung gibt (R23e) oder Feldelemente nachahmt (R23d) |

## 5. Spielfeld (Appendix A, S. 99–115) und Abgleich mit `field/field.json`
Ursprung der Zeichnung: Ecke links unten (Zuschauerblick, 0° nach oben, rote Alliance Station links). Mitte der Zeichnung bei 70,20″.
`field.json` liegt mit dem Ursprung in der Feldmitte und 0° = +x (rot → blau): x = Zeichnung − 70,20.

| Größe | Manual | `field.json` / Simulation | Stand |
| --- | --- | --- | --- |
| Innenmaß Wand zu Wand | **140,4″** (Portable, S. 110) / **140,5″** (Metal, S. 111); Wand 2,00″/1,27″ dick, 11,54″/11,5″ hoch | `feld_in` 144 | weicht ab (SIM-33, blockiert) |
| Toleranz Feldelemente / Startlage Objekte | ±1,0″ / ±1″ (T5, S. 74) | – | siehe Abschnitt 7 |
| Goal-Mitten | Raster 23,11 / 46,66 / 70,20 / 93,75 / 117,30 (S. 107) | ±23,546 / ±47,091 / 0 | **stimmt** |
| Goal-Höhen | 3,25″ (Allianz), 5,77″ (Quadrant, neutral), 8,77″ (Mitte); Glossar rundet auf 5,8″ und 8,7″ (S. 104, 118) | 3,25 / 5,8 / 8,7 | gerundet, Differenz 0,03–0,07″ |
| Goal-Öffnung | Ø 2,37″; Grundfläche 5,61″ (S. 104) | – | – |
| Pin | 6,50″ hoch, Ø 3,16″ am Flansch, Kegel Ø 1,40″ unten, Ø 2,35″ oben; Hälfte 2,93″ (S. 102). Das Glossar nennt „1,6″ Ø“ (S. 123): Zeichnung gilt | Radius 1,58 | stimmt mit der Zeichnung |
| Cup | 6,48″ hoch, Ø 3,16″ oben, Ø 2,32″ an der Naht (S. 103) | Höhe 6,5 | stimmt |
| Toggle | 25,99″ lang, Dreieck 2,03″ hoch, 13,20″ über dem Boden montiert; Start: **gelb nach oben und ins Feld** (S. 105, 112) | Start „neutral“ | stimmt |
| Loader | 4,02″ breit, nach der Zeichnung 14,37″ (abgesenkt) bzw. 22,97″ (angehoben) hoch; Abstände 11,44″ und 128,97″ von der unteren Kante (S. 106–107) | y = ±58,763 | stimmt |
| Autonomous Line / Midfield | Band 2,5″ breit; Midfield ist ein um 45° gedrehtes Quadrat, **Kantenlänge 34,05″** (S. 108) | `seite_in` 31,55 (Wertungsfläche), vorher 48 | angepasst (SIM-54), **Annahme offen, siehe 6.2** |
| AprilTags | je ein Tag an den neun Goals: Mitte = 0, Quadranten 1–4 (S. 113) | – | ungenutzt |

## 6. Befunde beim Abgleich (Tickets angelegt)
**6.1 Quadrant-Labels vertauscht (A-15, behoben am 30. Nov 2026).** Vorher lag `NEUTRAL_R2` (−23,546 / +47,091) im oberen Dreieck (Blue 2), `NEUTRAL_B2` (+23,546 / −47,091) im unteren
(Red 2); in `field.json` steht das jeweils andere Label. Fig. Q-1 und die Goal-Raster (S. 107, 124) bestätigen das; A-13 hatte es schon vermutet.
Folge in der Simulation (`sim/world.cpp`: Zone und Toggle kommen aus dem Label): rote Hälften in `NEUTRAL_R2` würden als gültig gewertet, obwohl dort
ein blauer Quadrant ist, und der falsche Toggle entschiede über die gelben Hälften. Die aktuellen Skills-Routen nutzen diese Goals nicht, spätere
Routen (und jede Bewertung der Goal-Reihenfolge) würden falsch gewertet.
Behebung: Koordinaten und Anfahrtswinkel der beiden Goals getauscht, die Namen bleiben (`NEUTRAL_R2` = Red 2 unten bei +23,546 / −47,091, `NEUTRAL_B2` = Blue 2 oben bei −23,546 / +47,091),
die zwei vorplatzierten Pins folgen ihren Goals; neuer Test prüft jedes Goal und jeden Toggle gegen sein Dreieck.

**6.2 Midfield 2× zu groß (SIM-54, angepasst am 1. Dez 2026, Annahme offen).** Die Bemaßung 34,05″ (S. 108) liegt in der Zeichnung **entlang einer Kante** der Raute, nicht an der Diagonale
(grobe Nachmessung am Bild: Feldbreite 140,4″ ≈ 745 Bildpunkte, Kante ≈ 175 Bildpunkte, also etwa 33″ – eine Diagonale von 34″ wäre 24″ lang). Die Raute hat damit eine Diagonale von etwa 48,15″.
`field.json` und `sim/game.cpp` benutzen 48″ als **Kante**: die Ecken lägen bei 33,9″ von der Mitte statt bei 24,1″, die Fläche ist rund doppelt so groß.
Das macht „Roboter im Midfield“ (8 Punkte je Roboter) und die Midfield-Parkposen in der Simulation zu großzügig. SIM-33 beschreibt 34,05″ als „Diagonale“,
das ist nach der Zeichnung nicht richtig. Offen: ob 34,05″ zwischen den Bandmitten oder den Außenkanten gemessen ist (SC6 zählt die **Innenkante** des Bands).
Umsetzung: `field.json` hat jetzt `seite_in` = 31,55 (Kante der Wertungsfläche = 34,05 − 2,5 Band), dazu `kante_bandmitte_in` 34,05, `band_in` 2,5 und die Quelle. **Das ist eine Annahme:** die Zeichnung
bezieht sich auf die Bandmitte („center of tape line aligns with center of 4 tiles“, S. 108), die Bemaßung bleibt aber unklar (die Kachel-Kreuzungen im Goal-Raster ergäben 33,3″ statt 34,05″; gälten die 34,05″
schon an der Innenkante, wäre `seite_in` = 34,05). Am Feld nachmessen. Auswirkung auf die Skills-Routen in der Simulation: keine, der Punktestand ist in 20 Seeds unverändert (Mittel 78,75), aber die geparkten
Roboter ragen nur noch **0,8–1,5″** (Runner, Minimum / Mittel) bzw. **1,7–2,5″** (Stacker) in die Raute; bei 30,8″ wären es 0,4 bzw. 1,4″. Mit ±1″ Feldtoleranz (T5) ist das knapp:
die Parkpose `MIDFIELD_R` gehört in A-09 und mit dem Menschen etwas tiefer ins Midfield.

**6.3 Bestätigt und kein Befund:** Goal-Koordinaten (alle neun), Preload und Loader-Lage, Toggle-Start, Pin- und Cup-Maße, RuleGuard-Grenzen (SG2 24″,
SG3 50″, SG6), Wertungspunkte 5/5/10/8 (laut `docs/rules_scoring.md` und Scorer-Tests), zwei Startposen in verschiedenen Dreiecken (`START_STACKER` links = Red 1, `START_RUNNER` unten = Red 2).
„Alle Motoren aus bei 0:00“ steht so nicht im Manual; es folgt aus dem Disable der Feldsteuerung (R9) und SC1c (Bewegung nach 0:00 zählt nicht,
kann eine Minor Violation sein). Die offene Plan-Frage „Dürfen die Roboter untereinander kommunizieren?“ ist mit VUR10b beantwortet: ja, über V5-Funk.

## 7. Folgen für das Ziel „kleinster, vorhersagbarer Fehler“
- **Das Feld selbst streut um ±1″** (Goals und Startlage der Objekte, T5), und jedes Feld ist leicht anders (T5, T7). Eine Odometrie, die auf 1 cm genau
  fährt, trifft ein Goal trotzdem nur so genau, wie das Goal auf diesem Feld liegt. Der Prüfstand (SIM-49) misst deshalb nur den Anteil Roboter-Fehler.
  Für den Lauf braucht es einen **Abgleich am Goal** (Distanzsensor, GPS-Streifen, AprilTags), nicht nur blinde Koordinaten.
- **Rechnerische Toleranz beim Setzen:** die Goal-Öffnung hat Ø 2,37″, der untere Pin-Kegel Ø 1,40″ (S. 102, 104): etwa ±0,5″ Spiel ganz unten, durch die Kegel
  etwas mehr. Das ist enger als die Feldtoleranz. Das ist eine Überschlagsrechnung der KI, kein Messwert.
- **Die GPS-Orientierung** im Manual ist „0° nach oben“ im Zuschauerblick (rote Station links); unser Feldplan hat 0° = +x (rot → blau). Das GPS-Heading muss
  im HAL/in config umgerechnet werden (TODO(HW) existiert); die Sensorkonvention steht nicht im Manual und ist in der VEX-Dokumentation nachzulesen.
- **AprilTags an allen Goals** (S. 113) und **GPS-Streifen im Skills-Feld** (RSC4a) sind zwei Wege, die Pose während des Laufs zu korrigieren; beides ist
  im Skills-Aufbau vorgesehen. Ein AI-Vision-Sensor ist als Sensor frei erlaubt (VUR12).
- **Stapel muss bei 0:00 stabil stehen** (SC1): ein wackelnder oder noch bewegter Stapel zählt im schlechteren Zustand; Roboter, die die 5 s gezielt ausnutzen, bekommen
  eine Minor Violation, und Bewegung nach 0:00 zählt nicht (SC1c). Das stützt D-16 (Halten nach „done“).
- **Toggles setzen sich nur, wenn kein Roboter sie berührt** (SC4b): die Toggle-Fahrt muss den Kontakt am Ende lösen.
- **Menschen am Loader:** Match Loads kommen von Hand. Q&A 3196 erlaubt das Einwerfen ausdrücklich auch im Autonomous Coding Skills Match; offen bleibt,
  ob ein Einwerfen, auf das der Roboter wartet oder das er per Sensor erkennt, schon ein Eingriff nach GG12 ist (Frage 1).
  Der Roboter darf nicht von einem Signal des Menschen abhängen (GG12 verbietet auch das „Auslösen von Sensoren“).

## 8. Offene Fragen für das offizielle Q&A (nur der erwachsene Team-Vertreter darf posten)
**Suche im öffentlichen Q&A (6. Dez 2026, DOC-04):** V5RC-Q&A https://events.vex.com/V5RC/2026-2027/QA (Druckansicht https://events.vex.com/faqs/51/printable,
nicht vollständig wörtlich gelesen) und VEX-U-Q&A https://events.vex.com/VURC/2026-2027/QA (Druckansicht https://events.vex.com/faqs/52/printable, ganz gelesen).
Keine der sechs Fragen ist vollständig beantwortet; Stand je Frage unten („→“). Fertige Texte zum Posten (Englisch, je Frage ein Post, Regel zitiert): `tasks/DOC-03.md`, Übergabe.

1. **Loader im Autonomous Coding Skills (VEX U):** RSC2e erlaubt Match Loads „jederzeit“ durch die roten Loader, GG12 verbietet jeden direkten oder indirekten Eingriff.
   Darf ein Fahrer-Teammitglied während des Autonomous von Hand einwerfen, auch zu einem Zeitpunkt, den der Roboter „erwartet“ (z. B. durch einen Sensor am Loader)?
   → **Teilweise beantwortet:** [Q&A 3196](https://events.vex.com/V5RC/2026-2027/QA/3196) (6. Aug 2026): Match Loads jederzeit durch die roten Loader, ausdrücklich auch im
   Autonomous Coding Skills Match. VEX U allgemein: [Q&A 3134](https://events.vex.com/VURC/2026-2027/QA/3134) (Pins und Cups im Autonomous, VUG4). Offen bleibt der GG12-Teil (Roboter wartet auf das Einwerfen).
2. **Startzustand der Goals im VEX-U-Skills-Match:** Der VEX-U-Feldaufbau (S. 86) legt einen gelb/gelben Pin ins Midfield-Goal, RSC4c verlangt leere Goals,
   VURS1 ändert nur die Match Loads. Welches gilt?
   → offen, kein Q&A gefunden (V5RC und VEX U).
3. **Startquadranten:** SG1d verbietet zwei Roboter im selben Quadranten, VURS3 verlangt legale Startpositionen für die rote Alliance. Bestätigen: ein Roboter in Red 1 (links),
   der andere in Red 2 (unten)?
   → offen. [Q&A 3180](https://events.vex.com/V5RC/2026-2027/QA/3180) erklärt laut Suche nur die Namen Red 1/Red 2 (V5RC, nicht wörtlich gelesen), nichts zu zwei Robotern in Skills.
4. **Autonomous Line im Skills-Match:** Gilt SG7 (nicht auf die gegnerische Seite fahren) im Autonomous Coding Skills Match, obwohl RSC2f „frei bewegen“ sagt und es keinen Gegner gibt?
   → offen. [Q&A 3221](https://events.vex.com/VURC/2026-2027/QA/3221) (9. Sep 2026) bestätigt SG7 für die Autonomous Period in VEX-U-**Head-to-Head**-Matches. Für Skills nimmt das
   Komitee einzelne SG-Regeln ausdrücklich aus (SG9/SG10: Q&A 3270, SG12: Q&A 3242), für SG7 gibt es keine solche Antwort. Bis zur Antwort: Routen so planen, dass sie mit und ohne SG7 gültig sind.
5. **Midfield-Grenze:** Zählt SC6 „zumindest teilweise im Midfield“ ab der Innenkante des Bands, und zählt ein Roboter, der nur das Band berührt?
   → **teilweise beantwortet durch das Glossar** (v2.1 und v2.2 gleich): das Midfield ist „bounded by the inner edges of the white tape line square“, ein Roboter nur über
   dem Band zählt danach nicht (Lesart der KI). Offen und für SIM-54 entscheidend: an welcher Bandkante die 34,05″ der Zeichnung gemessen sind. Kein Q&A gefunden.
6. **Redaktionell:** Glossar „Pin Ø 1,6″“ gegen Zeichnung Ø 3,16″ (S. 123 gegen S. 102).
   → offen; die Definition in v2.2 nennt weiter „approximately 1.6” (40mm) in diameter“.

## 9. Nicht gelesen oder nicht relevant für Skills
Elimination-Ablauf, Alliance Selection, Team-Rollen (T12–T19, Anhang D), VEX-AI-Regeln, Schiedsrichter-Ablauf und die allgemeinen Sicherheits-/Verhaltensregeln habe ich gelesen,
aber hier nur erwähnt, wo sie unseren Lauf berühren. Strafen und Violation Notes (Anhang C) betreffen im Skills-Match vor allem „score affecting“ (RSC1b): ein Verstoß wird nur
dann hart bewertet, wenn er die Punktzahl erhöht; eine Disqualifikation setzt den Lauf auf 0 (GG6, S. 45).

## 10. Änderungen v2.1 → v2.2 (Abgleich 6. Dez 2026, DOC-04)
Quelle: die offiziellen Vergleichsseiten `https://manuals.vex.com/compare/v5/override/v2.1/<abschnitt>/` (game, skills, vex-u, definitions, appendix-a,
appendix-c, appendix-d, robot, event, introduction). Die Seiten waren nur über ein Abrufwerkzeug lesbar, das Text in Teilen liefert (ein direkter Abruf wird von der Website
gesperrt, siehe docs/notes.md). **Ganz wörtlich gelesen:** game, skills, vex-u, definitions (Glossar), robot, appendix-a, appendix-c, appendix-d, introduction.
Nur teilweise: event und vex-ai (für Skills ohne Belang; in der Tabelle mit „Zusammenfassung“ markiert).

| Regel | v2.1 | v2.2 | Folge für uns |
| --- | --- | --- | --- |
| SG5.4 (Preload) | „Not contacting any **other** Goals, Loaders, Load Zones, or Toggles.“ | „Not contacting any Goals, Loaders, Load Zones, or Toggles.“ | keine Software-Folge; beim Aufstellen: Preload ohne Kontakt zu Goal, Loader, Load Zone und Toggle |
| SG7, Violation Note 2 | „… or **the interactions** described in SG7e …“ | „… or **intentional interactions** described in SG7e, …“ | keine; ob SG7 in Skills gilt, bleibt Frage 4 |
| SG9, Violation Notes 1 und 2 | Note 1 nennt „the Goal“; Note 2 ein Satz | beide nur noch für das **gegnerische Alliance-Goal**; Note 2 in 2a (absichtlich) und 2b (Objekte setzen/entfernen) geteilt | keine: SG9 gilt in Skills nicht (Q&A 3270) |
| SC7.1 (Autonomous Bonus) | Midfield-Position zählt nicht für den Autonomous Bonus | ebenso, ergänzt „(only at the end of the Match)“; „yellow Pins“ → „yellow Pin Halves“ | keine: SC7 betrifft Head-to-Head; im Skills-Match wertet RSC3 am Ende |
| GG1.1.3 (Hilfsmittel in der Alliance Station) | Beispiel „device to **align or** add Scoring Objects to a Loader“ | „device to add Scoring Objects to a Loader“ | Hinweis fürs Team am Loader: ein Hilfsmittel nur zum Ausrichten steht nicht mehr als Beispiel da; keine Software-Folge |
| Appendix C (Violations) | „Multiple Minor Violations within a Match or Tournament …“ | „Multiple Minor Violations **of the same rule** …“ | keine |
| Introduction (Q&A) | Bezug auf das „English-language PDF of the Game Manual“ | „English-language Game Manual at manuals.vex.com“ | bestätigt docs/notes.md (C-08): maßgeblich ist die Webversion |
| R19.11, R26 | Reinigungsmittel; Druckmesser „276-8748“ | Reinigungsmittel nur, wenn sie verdunsten oder abgewischt werden und nichts zurücklassen; Druckmesser aus den Kits 276-8750 und 276-8748 | keine (keine Pneumatik in der Software) |
| R28 (Änderungen an Elektronik) | keine Änderung an elektrischen/pneumatischen Teilen | „… except where noted below“; **neuer Punkt 7** für Sensoren mit Flansch-Montageplatte (Distance, Optical, Bumper): nur Flansche kürzen/abschneiden oder den Sensor auf seiner Platte gedreht wieder anschrauben; „The sensor must still be used with its original mounting plate“, eigene Platten verboten | Hardware: betrifft die Halter der Distanzsensoren (D-21/D-22). **Achtung VEX U:** VUR12 Punkt 7 (v2.2, ohne Änderungsmarkierung) sagt „R28 still applies in VEX U“, erlaubt aber das Drehen der Distance-/Optical-Sensorblöcke und **eigene Rückplatten** für diese Sensoren. Welche Lesart gilt, vor dem Bau der Halter klären (Mensch) |
| T10 (Zusammenfassung) | „approved by VEX Robotics“ | „approved by Global Robotics and Science Foundation“ | keine |

**Ohne Änderungsmarkierung:** RSC1–RSC5 (skills), SG1–SG4, SG6, SG8, SG10–SG13, SC1–SC6, SC8, GG2–GG18 (game), die ganze Seite vex-u (VURS1–VURS3, VUR, VUG),
das ganze Glossar (Owned, Pin, Pin Half, Placed, Possession, Scored, Midfield, Cup, Goal), Appendix A und Appendix D. Die Zeichnung „Tape Line Specifications“ (Midfield, 34,05 in)
ist in v2.1 und v2.2 **dieselbe Bilddatei** (`…/online-manual/assets/image/TapeLineSpecs.png`, gleicher Alternativtext „The diagonal tape segment is dimensioned at 34.05 in“).
Das Glossar sagt zum Midfield: „bounded by the inner edges of the white tape line square“ (Innenkante zählt, vgl. Frage 5 und SIM-54).

**Folgen:** RuleGuard (SG2 24″, SG3 50″, SG6) und Scorer (RSC3, SC2–SC6) bleiben unverändert; kein Code und kein neues Ticket nötig. SIM-54 (Midfield) bleibt wie es ist.
Neu aus dem Q&A und für Routen wichtig: in Skills sind **alle** Goals nutzbar (SG9/SG10 gelten nicht, Q&A 3270); der Scorer hat ohnehin keine Allianz-Sperre.
