---
id: DOC-03
phase: "5"
titel: Fragen ans offizielle VEX-Q&A stellen und Regelstand nach Manual v2.2 prüfen
status: blocked
owner:
branch:
depends: []
hw: nein
---

## Ziel
docs/rules_vexu_skills.md (Abschnitt 8) listet sechs Regelfragen, die das Manual nicht beantwortet (Loader im Autonomous, Startzustand der Goals im VEX-U-Skills-Match,
Startquadranten beider Roboter, SG7 im Skills-Match, Midfield-Grenze, Pin-Durchmesser im Glossar). Nur der erwachsene Team-Vertreter darf im Q&A posten (events.vex.com). Das ist eine Aufgabe für einen Menschen.
Zusätzlich: Game Manual **v2.2 erscheint am 3. Dez 2026** (gültig ab 10. Dez), danach 3.0 (28. Jan 2027) und 4.0 (25. Mär 2027). Nach jeder Version die Änderungsliste gegen die Datei prüfen.

## Fertig, wenn …
- Jede Frage mit Regelzitat im Q&A gestellt (Q&A-Leitlinien S. 16: je Frage ein Post, Regel zitieren), Antworten mit Link in docs/rules_vexu_skills.md eingetragen
- Nach v2.2: Änderungsliste gelesen, docs/rules_vexu_skills.md, docs/rules_scoring.md, RuleGuard und Scorer bei Abweichungen angepasst oder neue Tickets angelegt
- `board.py validate` grün

## Kontext
docs/rules_vexu_skills.md, DOC-02 (offene Fragen an den Menschen), docs/rules_scoring.md.

## Hardware-Prüfung
—

## Übergabe
**8. Dez 2026: Post 1 (GG12) ist gepostet (arjanssen), Antwort steht aus. Nicht noch einmal posten.** Bei Antwort: Link in docs/rules_vexu_skills.md Abschnitt 8 eintragen Post: https://events.vex.com/VURC/2026-2027/QA/3362 (VEX-U-Q&A; am 8. Dez 2026 öffentlich noch nicht abrufbar, HTTP 404).

**Stand 8. Dez 2026 (arjanssen/Claude): Nur noch Post 1 (GG12, Match Load und Sensor) posten.** Er betrifft uns, die Routen warten am Loader (`intake until=unit`).
Posts 2–6 nicht posten (gegen das Manual v2.1 geprüft):
- Post 2: VEX-U-Feld mit Pin gilt für Head-to-Head; in Skills ändert VURS1 nur die Match Loads, also RSC4c (Goals leer). Abbildung VURS1 zeigt das Goal leer.
- Post 3: VURS3 ersetzt RSC2a; SG1d verbietet nur denselben Quadranten, Red 1 + Red 2 ist erlaubt.
- Post 4: Annahme des Teams (Mensch): erlaubt, offizielle Skills-Läufe fahren auf beiden Seiten (Videos); passt zu RSC2f.
- Post 5: vorerst kleinster Wert (SIM-54), Messung am Feld folgt.
- Post 6: nur redaktionell, genaue Maße stehen in Appendix A.
Post 1 ohne den letzten Satz („Does the answer change …“), den beantworten RSC2e und Q&A 3196.

**Blockiert: wartet auf den Menschen (erwachsener Team-Vertreter postet im Q&A).** Der v2.2-Abgleich ist nach DOC-04 abgetrennt (Rat des Advisors), dort auch die Q&A-Suche.
Stand 6. Dez 2026 (DAVIDCOPCOP/Claude): Im öffentlichen Q&A beantwortet: nur Teile von Frage 1 (Q&A 3196: Match Loads auch im Autonomous Coding Skills). Neu gefunden und
damit erledigt: SG9/SG10 gelten in Skills nicht (Q&A 3270), SG12 gilt in Skills nicht (Q&A 3242). Alles in docs/rules_vexu_skills.md, Abschnitt 8 (nach Merge von DOC-04).

**Nächster Schritt (Mensch):** Die Posts unten einzeln posten (je Frage ein Post, Regel zitiert, Q&A-Leitlinien S. 16). Vorher das Zitat gegen die Webversion v2.2
(https://manuals.vex.com/v5/override/v2.2/) prüfen, die lokale PDF-Kopie ist am Rand abgeschnitten. Fragen zu VURS/VEX-U-Feld ins VEX-U-Q&A (https://events.vex.com/VURC/2026-2027/QA),
die übrigen ins V5RC-Q&A (https://events.vex.com/V5RC/2026-2027/QA). Antwort-Link danach in docs/rules_vexu_skills.md Abschnitt 8 eintragen, dann Status todo.

Post 1 (V5RC-Q&A) – Title: "GG12 and Match Loads a Robot waits for in Autonomous Coding Skills"
> Q&A 3196 confirms that Match Loads may be introduced through the red Alliance Loaders at any time during an Autonomous Coding Skills Match (RSC2e).
> <GG12> says: "During the Autonomous Period, Drive Team Members are not permitted to interact with the Robots in any way" and lists "Manually triggering sensors
> (including the Vision Sensor) in any way, even without touching them." If a Robot in an Autonomous Coding Skills Match waits at a Loader until a sensor on the
> Robot detects a newly introduced Match Load, and then continues its routine, is introducing that Match Load a violation of GG12? Does the answer change if the
> Robot does not wait but simply collects whatever is in the Loader when it arrives?

Post 2 (VEX-U-Q&A) – Title: "VEX U Robot Skills: does the Midfield Goal start with a yellow/yellow Pin?"
> The VEX U Field modifications say: "Only the Midfield Goal should begin the Match with a yellow/yellow Pin Placed in it." <RSC4c> says: "All Goals start the
> Match empty with no Placed Pins." <VURS1> only modifies the Match Loads for VEX U Robot Skills Matches. In a VEX U Robot Skills Match, does the Midfield Goal
> start empty (RSC4c) or with a yellow/yellow Pin Placed (VEX U Field modification)?

Post 3 (VEX-U-Q&A) – Title: "VEX U Robot Skills: starting Quadrants for two Robots"
> <VURS3> says: "Both Robots must start the Robot Skills Match in legal starting positions for the red Alliance. All other portions of rule SG1 apply."
> <SG1d> says: "Not contacting any other Robots, and not sharing a Quadrant with another Robot." <RSC2a> places "the Robot" in "the Quadrant adjacent to the red
> Alliance Station". Is it legal in a VEX U Robot Skills Match for one Robot to start in Red 1 (the Quadrant adjacent to the red Alliance Station) and the other
> Robot to start in Red 2, each meeting all other parts of SG1 (including SG1f, contacting the Field Perimeter on the red side of the Autonomous Line)?

Post 4 (V5RC-Q&A) – Title: "Does SG7 apply in Autonomous Coding Skills Matches?"
> <SG7> says Robots may not contact the foam tiles, Scoring Objects, or Field Elements on the opposing Alliance's side of the Autonomous Line during the
> Autonomous Period. <RSC2f> says: "Robots may move freely about the Field after the start of the Match." <RSC1> says all rules apply unless otherwise specified.
> Q&A 3270 and Q&A 3242 state that SG9, SG10 and SG12 do not apply in Robot Skills Matches. In an Autonomous Coding Skills Match (no opponent), may a Robot
> cross the Autonomous Line and contact tiles, Scoring Objects and Field Elements on the blue side?

Post 5 (V5RC-Q&A) – Title: "Appendix A Tape Line Specifications: which tape edge does the 34.05 in Midfield dimension refer to?"
> Appendix B defines the Midfield as "bounded by the inner edges of the white tape line square". The Tape Line Specifications drawing in Appendix A dimensions
> the diagonal tape segment of the Midfield at 34.05 in (864.8 mm), with 2.5 in wide tape. Is the 34.05 in measured along the inner edge, the centre line or the
> outer edge of the tape? (We need the size of the volume bounded by the inner edges to check <SC6> for Robots ending in the Midfield.)

Post 6 (V5RC-Q&A, redaktionell) – Title: "Pin diameter: Appendix B 1.6 in vs. Appendix A drawing"
> Appendix B defines a Pin as "approximately 1.6" (40mm) in diameter and 6.5" (165mm) tall". The Pin drawing in Appendix A shows 3.16 in at the widest
> point. Which diameter does the 1.6 in refer to, and is the definition intended to describe the widest diameter of the Pin?

## Verlauf
<!-- je Sitzung eine Zeile anhängen: Datum · Person · was gemacht wurde · Commit -->
2026-11-30 · Claude (KI) · Ticket angelegt (aus dem vollständigen Lesen des Game Manual v2.1) · –
2026-12-06 · DAVIDCOPCOP (Claude) · v2.2-Teil nach DOC-04 abgetrennt, Q&A durchsucht, Post-Entwürfe in die Übergabe, Status blocked (Q&A nur durch Menschen) · –
2026-12-08 · arjanssen (Claude) · Posts gegen das Manual geprüft, nur Post 1 bleibt · –
2026-12-08 · arjanssen (Mensch, per KI notiert) · GG12-Frage im Q&A gepostet, Antwort offen · –
