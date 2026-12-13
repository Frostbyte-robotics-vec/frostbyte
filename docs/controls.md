<!-- Erzeugt aus config/robot_a.hpp und config/robot_b.hpp mit frostbyte_controls_export. Nicht von Hand ändern. -->
# Fahrerbedienung

Greifen, Setzen und Fahren liegen auf beiden Robotern auf denselben Tasten. Jede manuelle Fahreingabe bricht laufende Makros am Antrieb sofort ab. Der Controller vibriert bei 15 s und 10 s Restzeit.

## robot_a

Sticks nach dem Startprofil „Tank“ (Tank):

| Taste | Aktion |
| --- | --- |
| Linker Stick (hoch/runter) | Linke Seite vor/zurück |
| Rechter Stick (hoch/runter) | Rechte Seite vor/zurück |
| R1 | Greifen |
| R2 | Setzen |
| L1 | Cup drehen |
| L2 | Langsam-Modus (gehalten) |
| B | Antrieb HOLD (gehalten) |
| A | Toggle setzen |
| X | Fahrassistenz an/aus (startet aus) |
| Y | Endgame-Modus (Lift einfahren + Hold) |

Fahrerprofile (Tuning, am Roboter mit dem Fahrer einstellen; das erste gilt beim Start):

| Profil | Sticks | Totzone | Exponent | Höchstgeschwindigkeit |
| --- | --- | --- | --- | --- |
| Tank | Tank | 0.05 | 1.0 | 1.00 |
| Tank vorsichtig | Tank | 0.08 | 3.0 | 0.70 |
| Arcade | Arcade | 0.05 | 2.0 | 1.00 |

Tank: linker Stick hoch/runter = linke Seite, rechter Stick hoch/runter = rechte Seite. Arcade: linker Stick hoch/runter fährt, rechter Stick links/rechts dreht.

## robot_b

Sticks nach dem Startprofil „Tank“ (Tank):

| Taste | Aktion |
| --- | --- |
| Linker Stick (hoch/runter) | Linke Seite vor/zurück |
| Rechter Stick (hoch/runter) | Rechte Seite vor/zurück |
| R1 | Greifen |
| R2 | Setzen |
| L1 | Cup drehen |
| L2 | Langsam-Modus (gehalten) |
| B | Antrieb HOLD (gehalten) |
| A | Toggle setzen |
| X | Fahrassistenz an/aus (startet aus) |

Fahrerprofile (Tuning, am Roboter mit dem Fahrer einstellen; das erste gilt beim Start):

| Profil | Sticks | Totzone | Exponent | Höchstgeschwindigkeit |
| --- | --- | --- | --- | --- |
| Tank | Tank | 0.05 | 1.0 | 1.00 |
| Tank vorsichtig | Tank | 0.08 | 3.0 | 0.70 |
| Arcade | Arcade | 0.05 | 2.0 | 1.00 |

Tank: linker Stick hoch/runter = linke Seite, rechter Stick hoch/runter = rechte Seite. Arcade: linker Stick hoch/runter fährt, rechter Stick links/rechts dreht.

