---
id: DOC-04
phase: "5"
titel: Regelstand nach Game Manual v2.2 abgleichen (Änderungen gegen v2.1, Regel-Dokumente, RuleGuard, Scorer)
status: in_progress
owner: DAVIDCOPCOP
branch: ticket/doc-04
depends: []
hw: nein
---

## Ziel
Aus DOC-03 abgetrennt: DOC-03 wartet auf das Posten im Q&A (nur der erwachsene Team-Vertreter), der Abgleich mit der neuen Manual-Version kann die KI allein machen.
Game Manual **v2.2** ist online (https://manuals.vex.com/v5/override/v2.2/, gültig ab 10. Dez 2026). Unsere Regel-Dokumente beruhen auf v2.1.

## Fertig, wenn …
- Nach v2.2: Änderungsliste gelesen, docs/rules_vexu_skills.md, docs/rules_scoring.md, RuleGuard und Scorer bei Abweichungen angepasst oder neue Tickets angelegt
- Änderungen gegen v2.1 belegt (Regelnummer, alte und neue Lesart, Link), auch für Zeichnungen in Appendix A, soweit erkennbar
- Bereits vorhandene Q&A-Antworten zu den sechs Fragen in docs/rules_vexu_skills.md (Abschnitt 8) mit Link eingetragen
- `board.py validate` grün

## Kontext
DOC-03 (Q&A-Fragen, bleibt beim Menschen), docs/rules_vexu_skills.md, docs/rules_scoring.md, SIM-54 (Midfield, Zeichnung S. 108), docs/notes.md (C-08: Webversion maßgeblich).

## Hardware-Prüfung
—

## Übergabe
Stand 6. Dez 2026 (DAVIDCOPCOP/Claude): Inhalt fertig, Ergebnis in docs/rules_vexu_skills.md (Kopf, Abschnitt 2, 7, 8, neuer Abschnitt 10) und docs/rules_scoring.md (Kopf).
- Änderungsliste: über die Vergleichsseiten https://manuals.vex.com/compare/v5/override/v2.1/<abschnitt>/ (die Webversion hat keine eigene Liste je Regel; Tabelle in /v2.2/introduction/ nennt nur Datum).
  Direkter Abruf (curl) wird von Cloudflare gesperrt (403), nur über das Web-Abrufwerkzeug lesbar; alle für Skills wichtigen Seiten ganz wörtlich gelesen (Umfang in Abschnitt 10, Vorgehen in docs/notes.md).
- Ergebnis: keine Änderung an RSC1–5, SC2–6, SG2/SG3/SG6, VURS → RuleGuard und Scorer unverändert, kein neues Ticket.
- Q&A (nur gelesen): 3196 (Match Loads auch im Autonomous Coding Skills), 3270 (SG9/SG10 gelten nicht in Skills), 3242 (SG12 nicht in Skills), 3221 (SG7 in VEX-U-Head-to-Head).
  Die sechs Fragen bleiben offen (Frage 1 nur teilweise); Post-Entwürfe stehen in tasks/DOC-03.md.
- Advisor-Rat (prägte das Vorgehen): DOC-03 teilen (Q&A beim Menschen, v2.2-Abgleich hier), Änderungen aus der Vergleichsquelle statt aus Zusammenfassungen, keine RuleGuard/Scorer-Änderung ohne eigenes Ticket.
- Für einen Menschen (Hardware): R28 Punkt 7 (v2.2, nur Original-Montageplatte) gegen VUR12 Punkt 7 (VEX U: eigene Rückplatten erlaubt) vor dem Bau der Distanzsensor-Halter klären.
- Midfield-Zeichnung (34,05 in) in v2.2 unverändert (gleiche Bilddatei); Glossar: Midfield = innerhalb der Innenkanten des Bands. Für SIM-54 bleibt offen, an welcher Kante 34,05 gemessen ist.

## Verlauf
<!-- je Sitzung eine Zeile anhängen: Datum · Person · was gemacht wurde · Commit -->
2026-12-06 · DAVIDCOPCOP (Claude) · Ticket angelegt (v2.2-Teil aus DOC-03 abgetrennt, Rat des Advisors) · –
2026-12-06 · DAVIDCOPCOP (Claude) · v2.2 gegen v2.1 über die Vergleichsseiten abgeglichen (keine Änderung an Wertung/RuleGuard), Q&A durchsucht, Dokumente und notes.md ergänzt · 3d70c74, fd4bc96
