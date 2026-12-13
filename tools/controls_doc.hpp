#pragma once

#include <string>

#include "config/robot_a.hpp"
#include "config/robot_b.hpp"
#include "match/driver_map.hpp"

// Erzeugt docs/controls.md aus der Belegung in config/ (C-03). Nur für Laptop-Werkzeug und Test; nicht im Roboter.
namespace frostbyte {

inline const char* button_label(Button b) {
    switch (b) {
        case Button::a: return "A";
        case Button::b: return "B";
        case Button::x: return "X";
        case Button::y: return "Y";
        case Button::up: return "Pfeil hoch";
        case Button::down: return "Pfeil runter";
        case Button::left: return "Pfeil links";
        case Button::right: return "Pfeil rechts";
        case Button::l1: return "L1";
        case Button::l2: return "L2";
        case Button::r1: return "R1";
        case Button::r2: return "R2";
    }
    return "?";
}

inline const char* action_label(Action a) {
    switch (a) {
        case Action::grab: return "Greifen";
        case Action::place: return "Setzen";
        case Action::rotate_cup: return "Cup drehen";
        case Action::endgame: return "Endgame-Modus (Lift einfahren + Hold)";
        case Action::toggle_place: return "Toggle setzen";
        case Action::assist_toggle: return "Fahrassistenz an/aus (startet aus)";
        case Action::slow: return "Langsam-Modus (gehalten)";
        case Action::hold: return "Antrieb HOLD (gehalten)";
    }
    return "?";
}

inline const char* sticks_label(StickLayout l) { return l == StickLayout::tank ? "Tank" : "Arcade"; }

// Zeilen für die Sticks; Tank und Arcade belegen sie verschieden (D-32).
inline std::string stick_rows(StickLayout l) {
    if (l == StickLayout::tank)
        return "| Linker Stick (hoch/runter) | Linke Seite vor/zurück |\n"
               "| Rechter Stick (hoch/runter) | Rechte Seite vor/zurück |\n";
    return "| Linker Stick (hoch/runter) | Fahren vor/zurück |\n| Rechter Stick (links/rechts) | Drehen |\n";
}

inline std::string controls_table(const char* robot, const Binding* bindings, int count, const DriverProfile* profiles,
                                  int profile_count) {
    std::string s = std::string("## ") + robot + "\n\nSticks nach dem Startprofil „" + profiles[0].name + "“ (" +
                    sticks_label(profiles[0].sticks) + "):\n\n| Taste | Aktion |\n| --- | --- |\n";
    s += stick_rows(profiles[0].sticks);
    for (int i = 0; i < count; ++i)
        s += std::string("| ") + button_label(bindings[i].button) + " | " + action_label(bindings[i].action) + " |\n";
    s += "\nFahrerprofile (Tuning, am Roboter mit dem Fahrer einstellen; das erste gilt beim Start):\n\n| Profil | "
         "Sticks | Totzone | Exponent | Höchstgeschwindigkeit |\n| --- | --- | --- | --- | --- |\n";
    for (int i = 0; i < profile_count; ++i)
        s += std::string("| ") + profiles[i].name + " | " + sticks_label(profiles[i].sticks) + " | " +
             std::to_string(profiles[i].drive.deadband).substr(0, 4) + " | " +
             std::to_string(profiles[i].drive.exponent).substr(0, 3) + " | " +
             std::to_string(profiles[i].drive.max_speed).substr(0, 4) + " |\n";
    s += "\nTank: linker Stick hoch/runter = linke Seite, rechter Stick hoch/runter = rechte Seite. "
         "Arcade: linker Stick hoch/runter fährt, rechter Stick links/rechts dreht.\n";
    return s + "\n";
}

inline std::string controls_markdown() {
    std::string s =
        "<!-- Erzeugt aus config/robot_a.hpp und config/robot_b.hpp mit frostbyte_controls_export. Nicht von Hand "
        "ändern. -->\n"
        "# Fahrerbedienung\n\n"
        "Greifen, Setzen und Fahren liegen auf beiden Robotern auf denselben Tasten. Jede manuelle Fahreingabe bricht "
        "laufende Makros am Antrieb sofort ab. Der Controller vibriert bei 15 s und 10 s Restzeit.\n\n";
    s += controls_table(config::robot_a::robot_name, config::robot_a::bindings, config::robot_a::bindings_count,
                        config::robot_a::profiles, config::robot_a::profile_count);
    s += controls_table(config::robot_b::robot_name, config::robot_b::bindings, config::robot_b::bindings_count,
                        config::robot_b::profiles, config::robot_b::profile_count);
    return s;
}

}  // namespace frostbyte
