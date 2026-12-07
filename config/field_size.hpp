#pragma once

// Innenweite des Felds in Zoll für den Roboter (Wände bei ±field_in / 2), gebraucht vom Partikelfilter (D-30, ADR-060).
// Quelle ist field/field.json (feld_in); der Roboter liest kein JSON. test/test_localization_setup.cpp prüft die Gleichheit:
// Wert nur zusammen mit field.json ändern. Offen: 144 gegen 140,5 in (SIM-33), vor dem Einschalten von mcl klären.
namespace config {
inline constexpr double field_in = 144.0;
}  // namespace config
