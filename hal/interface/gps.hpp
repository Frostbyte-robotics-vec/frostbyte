#pragma once

namespace frostbyte::hal {

// Lage des Sensors selbst (nicht des Drehmittelpunkts; den Einbauversatz rechnet lib/estimation/gps_mount.hpp heraus) in
// Feldkonvention: Ursprung Feldmitte, Zoll, 0° = rote -> blaue Station, gegen den Uhrzeigersinn positiv. Eine HAL-Umsetzung
// muss Ursprung, Achsen und Drehsinn ihres Geräts darauf umrechnen (PROS: TODO(HW) in hal/pros/pros_devices.hpp).
struct GpsReading {
    bool valid = false;  // false: keine Messung oder Sensor ausgefallen
    double x_in = 0.0;
    double y_in = 0.0;
    double heading_deg = 0.0;
    double error_in = 0.0;
};

class Gps {
public:
    virtual ~Gps() = default;

    virtual GpsReading read() const = 0;
};

}  // namespace frostbyte::hal
