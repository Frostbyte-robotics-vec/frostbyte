#pragma once

#include <cmath>

#include "core/units.hpp"
#include "estimation/gps_fusion.hpp"
#include "hal/interface/gps.hpp"

// Einbaulage des GPS-Sensors (D-20, ADR-016-Nachtrag). Der Sensor misst seine eigene Lage, nicht die des Drehmittelpunkts.
// Hier, und nur hier, wird der Versatz herausgerechnet (der PROS-Wrapper bekommt keinen Offset, sonst doppelt).
namespace frostbyte {

// Versatz des Sensors zum Drehmittelpunkt im Roboter-System (x nach vorn, y nach links, Zoll) und Drehwinkel des Sensors
// gegenüber der Roboter-Vorwärtsrichtung (gegen den Uhrzeigersinn positiv). Am Roboter messen: TODO(HW) in config/.
struct GpsMount {
    double x_in = 0.0;
    double y_in = 0.0;
    double heading_offset_deg = 0.0;
};

constexpr bool gps_mount_valid(const GpsMount& m) {
    // constexpr-taugliche Endlichkeitsprüfung (std::isfinite ist erst ab C++23 constexpr)
    auto finite = [](double v) { return v == v && v - v == 0.0; };
    return finite(m.x_in) && finite(m.y_in) && finite(m.heading_offset_deg);
}

// Rohmessung des Sensors (Feldsinn, siehe hal/interface/gps.hpp) -> Pose des Drehmittelpunkts. Das Roboter-Heading kommt aus
// dem GPS selbst (Sensor-Heading minus Einbauwinkel), damit eine Drehung auf der Stelle die Position nicht verschiebt.
inline GpsReading gps_center_reading(const hal::GpsReading& raw, const GpsMount& m) {
    GpsReading out;
    if (!raw.valid || !std::isfinite(raw.x_in) || !std::isfinite(raw.y_in) || !std::isfinite(raw.heading_deg) ||
        !std::isfinite(raw.error_in))
        return out;
    const double h_deg = wrap_deg(raw.heading_deg - m.heading_offset_deg);
    const double h = deg_to_rad(h_deg);
    out.valid = true;
    out.x_in = raw.x_in - (std::cos(h) * m.x_in - std::sin(h) * m.y_in);
    out.y_in = raw.y_in - (std::sin(h) * m.x_in + std::cos(h) * m.y_in);
    out.heading_deg = h_deg;
    out.error_in = raw.error_in;
    return out;
}

}  // namespace frostbyte
