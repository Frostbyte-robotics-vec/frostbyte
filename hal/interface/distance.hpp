#pragma once

namespace frostbyte::hal {

// Distanzsensor (D-21, ADR-056): Abstand vom Sensor bis zum ersten Objekt entlang seiner Blickrichtung, in Zoll.
// Einbaulage (Versatz, Richtung) steht in config/ und wird in lib/estimation/wall_reset.hpp verrechnet, nicht hier.
struct DistanceReading {
    bool valid = false;  // false: nicht verbunden, Fehler oder kein Objekt in Reichweite
    double distance_in = 0.0;
    int confidence = -1;  // 0 (unsicher) … 63 (sicher); -1 = vom Gerät nicht geliefert (z. B. PROS unter 200 mm)
};

class DistanceSensor {
public:
    virtual ~DistanceSensor() = default;

    virtual DistanceReading read() const = 0;
    virtual bool connected() const = 0;
};

}  // namespace frostbyte::hal
