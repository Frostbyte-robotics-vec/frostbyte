#pragma once

#include <cstdint>

#include "core/snapshot.hpp"

// Eingaben vom Fahrer-Controller. Keine PROS-Header (CLAUDE.md); die PROS-Seite liegt in
// hal/pros/pros_controller_input.hpp. read() blockiert nicht und darf im Steuer-Task laufen.
namespace frostbyte::hal {

// Stick-Rohwert -127..127 -> -1..1. Alles ausserhalb ist ein Fehlerwert (PROS_ERR = INT32_MAX) und zählt als 0, sonst
// ergäbe ein Lesefehler Vollgas.
inline double axis_from_raw(std::int32_t raw) { return raw < -127 || raw > 127 ? 0.0 : raw / 127.0; }
// Nur genau 1 ist gedrückt; ein Fehlerwert ist es nicht.
inline bool button_from_raw(std::int32_t raw) { return raw == 1; }

class ControllerInputSource {
public:
    virtual ~ControllerInputSource() = default;

    // Nicht verbunden oder Fehler: Sticks 0, keine Taste.
    virtual ControllerInput read() = 0;
};

}  // namespace frostbyte::hal
