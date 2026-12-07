# ADR-003: PROS-Projekt im Repo-Wurzelverzeichnis, feste Versionen

Status: angenommen (1. Nov 2026), Ticket S-01

## Entscheidung
- Das PROS-Projekt liegt im Wurzelverzeichnis (`project.pros`, `Makefile`, `common.mk`, `firmware/`, `include/`, `src/`), damit `make ROBOT=stacker|runner` wie in CLAUDE.md funktioniert.
- Feste Versionen: PROS-Kernel **4.2.2**, LemLib **0.5.6** (verlangt Kernel `^4.2.1`), liblvgl **9.2.0** (Brain-Display, Build-Datum und Version anzeigen). Alle drei werden mit eingecheckt (`include/`, `firmware/`), damit ein Build ohne Netz und ohne `pros conduct apply` gelingt.
- LemLib-Header dürfen nur in `hal/pros/` und `src/` eingebunden werden, nie in `lib/` (ADR-001: LemLib hinter eigener Schnittstelle).
- `ROBOT` hat keinen Standardwert; ohne gültigen Wert bricht `make` ab (außer `make clean`).
- Je Roboter eigene Verzeichnisse: `bin/<robot>/` und `.d/<robot>/`. Sonst würde `make ROBOT=runner` nach `make ROBOT=stacker` Objekte mit dem falschen `-DFROSTBYTE_ROBOT_*` wiederverwenden.
- Das Makefile setzt `-DFROSTBYTE_ROBOT_STACKER` bzw. `-DFROSTBYTE_ROBOT_RUNNER`; `config/robot.hpp` wählt daraus `config/stacker.hpp` oder `config/runner.hpp`.

## Abweichungen von der PROS-Vorlage
- `common.mk`: eine Zeile, `DEPDIR := .d` wurde zu `DEPDIR ?= .d`, damit das Makefile ein Verzeichnis je Roboter setzen kann. Nach `pros conduct upgrade` prüfen, ob die Änderung noch da ist.
- Das Beispielverzeichnis `static/` ist entfernt. `firmware/hot-cold-asset.mk` setzt `bin/` fest im Pfad voraus und bricht mit `BINDIR=bin/<robot>`. Sobald Assets eingebettet werden sollen (z. B. LemLib-Pfade), muss diese Regel angepasst werden.

- `USE_PACKAGE:=0` (ein Monolith je Roboter, ca. 0,4 MB). `pros upload` liest die Ausgabe-Pfade (`hot_output`/`cold_output`) fest aus `project.pros`; die gibt es nur einmal, `bin/<robot>/` aber je Roboter. Mit Monolith lädt man die Datei explizit hoch:
  `py -m pros.cli.main upload bin/stacker/monolith.bin --target v5 --name stacker` (bzw. `runner`).

## Folgen
- `tools/format.py` (S-04) durchsucht `include/`; dort liegen fremde Header (pros, liblvgl, lemlib, fmt). Beim Zusammenführen von S-04 und S-01 muss `include/` aus der Format-Prüfung ausgenommen werden (ausgenommen sein sollten auch `firmware/` und alles fremde unter `include/`).
- `project.pros` enthält absolute Pfade der Maschine, die es erzeugt hat (`location`). `make` nutzt die Datei nicht; nur `pros`-Befehle lesen sie.

## Nachtrag F-17 (7. Dez 2026): lokale Roboterwahl für den PROS-Knopf
- Eine nicht eingecheckte Datei `robot.local.mk` (Inhalt `ROBOT ?= stacker` oder `ROBOT ?= runner`) darf je Rechner den Roboter vorgeben. `ROBOT=…` auf der Kommandozeile übersteuert sie. Ohne die Datei gilt weiter: kein Standardwert.
- Nur mit der Datei wird nach jedem Bau `bin/<robot>/monolith.bin` nach `bin/monolith.bin` kopiert; dort sucht `pros upload` (und damit „Build & Upload“). `make clean` löscht die Kopie.
- Risiko, bewusst in Kauf genommen: Der Knopf spielt immer den Roboter der Datei auf, auch wenn der andere am Kabel hängt (Rolle, Footprint und Funk-Rolle sind dann falsch). Wer beide bespielt, ändert die Datei vorher oder nutzt den Befehl mit Dateinamen.
- Der Knopf ruft `pros upload` ohne Datei und ohne Slot auf: Er schreibt nach **Slot 1** unter dem Projektnamen `frostbyte` und überschreibt damit auch einen dort liegenden Release (docs/release.md). Am Turnier nicht benutzen.
- Dateiwahl laut Quelltext der PROS-CLI (`pros/cli/upload.py`, `v5_device.py`, Zweig develop, am 7. Dez gelesen; nicht am Brain geprüft): `bin/monolith.bin`, außer `bin/hot.package.bin` und `bin/cold.package.bin` existieren und sind neuer (bei `USE_PACKAGE:=0` entstehen sie nicht).
- Wird die Datei gelöscht, bleibt eine alte `bin/monolith.bin` liegen: einmal selbst löschen.

## Nachtrag F-18 (7. Dez 2026): liblvgl beim Monolith-Link ganz einbinden
- Befund am Brain: Programm lief, Display schwarz. Mit `USE_PACKAGE:=0` band der Linker aus `liblvgl.a` nichts ein: die Verweise aus den PROS-Headern sind schwach und `libpros.a` liefert einen schwachen Platzhalter für `display_initialize`. Es gibt dabei keine Fehlermeldung.
- Korrektur im Makefile (nicht in common.mk): `--whole-archive firmware/liblvgl.a --no-whole-archive` vor die Bibliotheksgruppe; `monolith.elf` hängt außerdem am Makefile, damit alte Builds neu gebunden werden.
- Prüfung: `python3 tools/check_display_link.py bin/<robot>/monolith.elf` (CI, Job „roboter“).
- Preis: das Programm wächst von etwa 0,47 MB auf 0,77 MB. Nach `pros conduct upgrade` prüfen.
- `USE_PACKAGE:=1` (der PROS-Normalfall) wurde nicht gewählt, siehe die Gründe oben.

