#pragma once

#include <cstdint>
#include <vector>

#include "estimation/wall_reset.hpp"
#include "hal/interface/distance.hpp"
#include "sim/collision.hpp"
#include "sim/drive.hpp"
#include "sim/json.hpp"
#include "sim/rng.hpp"

// Distanzsensoren in der Simulation (D-21, ADR-056). Strahl vom Sensor gegen Feldwände, stehende Feldobjekte (Kreise) und den
// anderen Roboter (Rechteck); Messwert = nächster Treffer + Rauschen, ungültig bei Aussetzer oder außerhalb der Reichweite.
// Alle Zahlen aus sim_params.json (roboter.<name>.sensoren.distanz, schaetzung). Ohne Block oder mit aktiv = false aus.
namespace frostbyte::sim {

struct DistanceSimParams {
    bool enabled = false;
    double max_range_in = 0.0;              // weiter weg: kein Objekt erkannt (ungültig)
    double sigma_in = 0.0;                  // Rauschen je Messung
    double dropout_fraction = 0.0;          // Anteil ungültiger Messungen
    DistanceMount mount[kDistanceSides]{};  // Einbaulage je Seite in der Simulation; nicht endlich = kein Sensor
};

// Liest den optionalen Block "distanz" aus roboter.<name>.sensoren. Fehlt er: aus. Wirft bei Unsinn.
DistanceSimParams load_distance_params(const Json& sensoren);

// Entfernung vom Punkt (x, y) in Richtung dir_deg bis zum ersten Hindernis; Wände bei ±half_field_in. Kreise und Rechtecke,
// in denen der Punkt selbst liegt, zählen nicht (der eigene Roboter steht nicht in der Liste).
double ray_distance_in(double x_in, double y_in, double dir_deg, double half_field_in,
                       const std::vector<Circle>& circles, const std::vector<Box>& boxes);

// config/-Werte für die Simulation: nicht endliche Einbaulagen (TODO(HW)) ersetzt die Simulation durch ihre Modellwerte (wie
// sim_localization_config bei den Tracking-Rädern); endliche bleiben. Schwellen bleiben aus config/.
DistanceConfig sim_distance_config(const DistanceConfig& robot, const DistanceSimParams& p);

class DistanceModel {
public:
    DistanceModel(const DistanceSimParams& p, double noise_scale, std::uint64_t seed);

    bool present(DistanceSide side) const;
    // Messung des Sensors dieser Seite bei wahrer Pose truth.
    hal::DistanceReading measure(DistanceSide side, const Pose& truth, double half_field_in,
                                 const std::vector<Circle>& circles, const std::vector<Box>& boxes);

private:
    DistanceSimParams p_;
    double noise_scale_;
    Rng rng_;
};

}  // namespace frostbyte::sim
