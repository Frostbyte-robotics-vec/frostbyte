# ADR-014: Fahrer-Belegung als Absichten (Intents)

Status: angenommen (1. Nov 2026), Ticket C-03. Der Advisor (Opus) hat die Platzierung und die Aufteilung vorgegeben.

## Entscheidung
- `lib/match/driver_map.hpp` (Schicht 2) bildet die Controller-Eingabe auf `DriverIntent` ab: ein `DriveRequest` plus Aktionen (Greifen, Setzen, Cup drehen, Endgame, Toggle setzen, Assistenz an/aus, Langsam, Hold). Sie ruft keine Subsysteme auf. Die Makros setzen die Tickets der Subsysteme um (M-01, M-03, M-04, …).
- Die Controller-Eingabe (`ControllerInput`) ist Teil des `Snapshot` (`lib/core/snapshot.hpp`), kein zweiter Eingabetyp.
- Die Belegung (Aktion → Taste) und die Fahrerprofile liegen pro Roboter in `config/stacker.hpp` und `config/runner.hpp`, jetzt in `config::stacker` bzw. `config::runner`, damit Tests beide einbinden können. `config/robot.hpp` übernimmt den gewählten Roboter nach `config::`.
- Standard-Layout (V5): linker Stick vor/zurück, rechter Stick drehen; R1 Greifen, R2 Setzen, L1 Cup drehen, L2 Langsam (gehalten), B Hold (gehalten), A Toggle setzen, X Assistenz an/aus, Y Endgame (nur Stacker). Das ist Entwurf, keine Hardware-Tatsache; der Fahrer bestätigt ihn am Roboter.
- Manuelle Stick-Eingabe außerhalb der Totzone setzt `manual_drive`; Fahr-Makros müssen dann abbrechen. Hold gilt nur ohne Stick-Eingabe.
- Assistenz startet immer aus und wird nur per Taste umgeschaltet.
- Endgame-Vibration: `endgame_rumble(vorher_s, jetzt_s)` ist true im Zyklus, in dem die Restzeit 15 s oder 10 s erreicht oder überspringt.
- Export: `frostbyte_controls_export docs/controls.md` erzeugt die Tabelle aus denselben Daten. Ein Test vergleicht die eingecheckte Datei mit der Ausgabe, damit sie nicht veraltet.

## Offen
- Hat der Runner Lift/Endgame? Bis zur Klärung hat er keine Endgame-Taste.
- Anbindung an Controller und Motoren (src/) folgt; bis dahin nutzt nichts in `src/` den `DriverMap`. Die Header kompilieren für ARM, weil `config/robot.hpp` sie einbindet; ihr Verhalten ist nur auf dem Laptop getestet.

## Nachtrag D-32 (7. Dez 2026): Tank Drive
- Das Team fährt Tank. Jedes Fahrerprofil (`DriverProfile`) hat jetzt eine Stick-Belegung `sticks` (`StickLayout::arcade` oder `tank`, ohne Angabe `arcade`); sie liegt mit Kurve und Höchstgeschwindigkeit in `config/`, damit ein Profilwechsel Fahrgefühl und Belegung zusammen wechselt.
- Tank: linker Stick hoch/runter = linke Seite, rechter Stick hoch/runter = rechte Seite, Querachsen ungenutzt. `DriveRequest` hat dafür `left`/`right` und `DriveMode::tank`; der Antrieb wendet Totzone, Exponent, Höchstgeschwindigkeit und Langsam-Modus **je Seite** an und mischt nicht. Timeout und Ablösen von HOLD wie Arcade.
- `manual_drive` zählt bei Tank beide Hochachsen (links_y, rechts_y), bei Arcade wie bisher links_y und rechts_x. Hold gilt weiter nur ohne Stick-Eingabe.
- Profile beider Roboter: „Tank“ (Startprofil, linear: Exponent 1,0 wie in der letzten Saison mit EZ-Template `opcontrol_tank`, Stick-Kurve 0), „Tank vorsichtig“ (Werte des bisherigen Profils „Vorsichtig“), „Arcade“ (Werte des bisherigen „Standard“). Alles Tuning-Startwerte; der Fahrer bestätigt sie am Roboter.
- Coast beim Fahren und kein aktives Bremsen wie in der letzten Saison: der Antrieb setzt im Fahren `hold = false` (wie bisher). Wer die Motoren anschließt, ist D-33.

## Nachtrag D-33: Fahrerfahren im Steuer-Task (7. Dez 2026)
- `lib/match/driver_drive.hpp`: DriverMap → DriveSubsystem → `GuardCommand`; nur in der Fahrerphase, geschrieben über `guarded_write()` (ADR-027).
- `hal/interface/controller_input.hpp` mit PROS-Seite in `hal/pros/`. Fehlerwerte (`PROS_ERR`) und ein getrennter Controller zählen als 0, sonst ergäbe ein Lesefehler Vollgas.
- Bremsmodus der Antriebsmotoren: `drive_motor.stop` in config/. `drive_brake` aus D-16 gilt nur für den MotionController und ist noch nicht verdrahtet (A-10); soll er dort bremsen, muss der Motor-Bremsmodus dazu passen.
- Bei coast wirkt HOLD (Taste B) wie Loslassen.
- Der Advisor (Opus) hat vorgegeben: coast zunächst nur beim Stacker; der Runner bleibt offen, bis seine Drehrichtungen bestätigt sind (F-09).
