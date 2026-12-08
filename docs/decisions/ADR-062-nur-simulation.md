# ADR-062: Repo nur noch für die Simulation

Datum: 8. Dez 2026 · Status: angenommen (Teamentscheidung, mitgeteilt von arjanssen) · Ticket F-20

## Entscheidung
Der echte Roboter-Code wird in einem separaten Programm außerhalb dieses Repos geschrieben. Dieses Repo enthält die Simulation und was sie braucht.

## Entfernt
src/, hal/pros/, include/, firmware/, Makefile, common.mk, project.pros, version.txt, CI-Job `roboter`, Anleitungen zum Flashen und 33 Tickets zum echten Roboter.

## Behalten
lib/, hal/interface/, hal/sim/, config/ (die Simulation bindet sie ein) mit ihren Laptop-Tests; sim/, field/, routes/, tools/, Webseite.
Teile von lib/, die nur der Roboter brauchte, bleiben vorerst liegen; sie später zu entfernen wäre ein eigenes Ticket.

## Folgen
- Roboter und Simulation teilen keinen Code mehr: Was die Simulation zeigt, gilt für das separate Programm nur, soweit dort dasselbe gerechnet wird.
- Das separate Programm schreibt nicht unser Log-Format. Messwerte kommen als Zahlen in sim/sim_params.json und field/field.json.
- ADRs, die den Roboter betreffen (z. B. 003, 021, 042), sind historisch.

## Zurückholen
Git-Tag `vor-nur-simulation-2026-12-08`.
