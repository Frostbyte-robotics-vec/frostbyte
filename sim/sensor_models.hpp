#pragma once

#include <cmath>
#include <cstdint>
#include <string>

#include "estimation/gps_fusion.hpp"
#include "estimation/odometry.hpp"
#include "sim/distance_model.hpp"
#include "sim/json.hpp"
#include "sim/rng.hpp"

// Sensormodelle der Simulation (SIM-03): machen aus wahren Größen die Messwerte, die der Roboter sieht.
// Alle Zahlen kommen aus sim_params.json (roboter.<name>.sensoren), das Rauschprofil (none/realistic/harsh) skaliert
// Fehler, Rauschen, Drift und Aussetzer gemeinsam. Zufall nur über sim::Rng; jedes Modell hat einen eigenen Strom
// (Seed + Kennzahl), das Ergebnis hängt also nicht von der Aufrufreihenfolge der Modelle ab.
namespace frostbyte::sim {

// Näherungsweise N(0, 1): Summe von 12 Gleichverteilten minus 6. Nur Grundrechenarten, daher auf jeder Plattform
// bit-gleich (kein log/cos wie bei Box-Muller). Werte liegen in [-6, 6].
double gauss(Rng& rng);

// Tracking-Rad (Roboter A) bzw. Antriebsencoder (Roboter B): Wegmessung mit festem Skalierungsfehler und Rauschen je Takt.
struct OdometryParams {
    double scale_error = 0.0;  // Betrag, Vorzeichen wird je Lauf gezogen (0.005 = 0,5 %)
    double sigma_in_per_tick = 0.0;
    double resolution_in = 0.0;  // SIM-50: Weg je Tick, auf die Summe gerundet; 0 = stufenlos
};

struct ImuParams {
    double drift_deg_per_min = 0.0;  // Betrag, Vorzeichen wird je Lauf gezogen
    double sigma_deg = 0.0;          // Rauschen je Messung
    double resolution_deg = 0.0;     // SIM-50: Stufe des Messwerts; 0 = stufenlos
};

struct GpsParams {
    double sigma_in = 0.0;               // Positionsrauschen im Stand
    double sigma_deg = 0.0;              // Rauschen der Blickrichtung
    double dropout_fraction = 0.0;       // Anteil ungültiger Messungen
    double quality_loss_per_in_s = 0.0;  // Güteverlust je Zoll/Sekunde Fahrgeschwindigkeit
};

// GPS-Fusion im Steuertakt (SIM-44, estimation/gps_fusion.hpp). Ohne Block fusion in sim_params.json aus. params setzt
// load_config() aus config/<roboter>.hpp (localization.gps.fusion, D-20): eine Quelle für Roboter und Simulation.
struct FusionSimParams {
    bool enabled = false;
    GpsFusionParams params{};
};

// Lokalisierung wie am Roboter (D-25, sim/localization_sim.hpp). Ohne Block "lokalisierung" aus.
enum class FaultSensor { none, parallel, perpendicular, imu, drive, imu2, parallel2 };

// Ausfall-Szenario: ab from_s ist diese Quelle ungültig (Kabel gezogen). none = kein Ausfall.
struct LocalizationFault {
    FaultSensor sensor = FaultSensor::none;
    double from_s = 0.0;
};

// Zweites Parallelrad (D-28): aktiv schaltet in der Simulation parallel_count = 2 ein (an und aus, unabhängig von config/);
// y_in = physische Lage im Sensormodell, gilt für die Software nur, solange config/ NaN hat.
struct Parallel2SimParams {
    bool enabled = false;
    double y_in = 0.0;
};

// Zweite IMU (D-19): eigenes Modell mit eigenem Zufallsstrom. aktiv schaltet in der Simulation imu_count = 2 ein (wie
// fusion.aktiv das GPS); die Schwelle disagree_deg kommt aus config/.
struct Imu2SimParams {
    bool enabled = false;
    ImuParams imu{};
};

struct LocalizationSimParams {
    bool enabled = false;
    TrackingGeometry mount{};        // physische Lage der Tracking-Räder (Sensormodell), x vorn / y links, Zoll
    OdometryParams drive_encoder{};  // Antriebsencoder links/rechts: Skalierungsfehler und Rauschen je Takt
    LocalizationFault fault{};
    Parallel2SimParams parallel2{};
    Imu2SimParams imu2{};
};

struct SensorParams {
    OdometryParams odometry;
    bool odometry_is_tracking = false;  // true: "tracking" (Tracking-Rad), false: "encoder"
    ImuParams imu;
    GpsParams gps;
    FusionSimParams fusion;
    LocalizationSimParams localization;  // D-25; Tracking-Rauschen der Räder kommt aus odometry ("tracking")
    DistanceSimParams distance;          // D-21, sim/distance_model.hpp
    bool mcl_enabled = false;  // D-22: Partikelfilter (config/ mcl) an; braucht lokalisierung und distanz aktiv
    double noise_scale = 1.0;
};

// Liest roboter.<robot>.sensoren und rauschen_profile.<profile>.skala. Fehlende Schlüssel: std::runtime_error.
SensorParams load_sensor_params(const Json& params, const std::string& robot, const std::string& profile);

class OdometryModel {
public:
    OdometryModel(const OdometryParams& p, double noise_scale, std::uint64_t seed);

    // Wahrer Weg dieses Takts (vorzeichenbehaftet) -> aufsummierte Messung.
    void step(double true_delta_in);
    // Mit Auflösung (SIM-50): die Summe wird auf ganze Ticks gerundet, nicht jeder Schritt (kein Driften).
    double measured_in() const {
        return resolution_ > 0.0 ? std::round(measured_in_ / resolution_) * resolution_ : measured_in_;
    }
    double scale() const { return scale_; }  // 1 ± Skalierungsfehler dieses Laufs

private:
    Rng rng_;
    double scale_;
    double sigma_;
    double resolution_;
    double measured_in_ = 0.0;
};

class ImuModel {
public:
    ImuModel(const ImuParams& p, double noise_scale, std::uint64_t seed);

    // Wahre Blickrichtung zur Zeit t_s -> Messwert in (-180, 180]: Wahrheit + Drift * t + Rauschen.
    double measure_deg(double true_heading_deg, double t_s);
    double drift_deg_per_s() const { return drift_deg_s_; }

private:
    Rng rng_;
    double drift_deg_s_;
    double sigma_deg_;
    double resolution_deg_;
};

struct GpsSample {
    bool valid = false;
    double x_in = 0.0;
    double y_in = 0.0;
    double heading_deg = 0.0;
    double error_in = 0.0;  // gemeldete Güte (1 Sigma), wächst mit der Fahrgeschwindigkeit
};

class GpsModel {
public:
    GpsModel(const GpsParams& p, double noise_scale, std::uint64_t seed);

    GpsSample measure(double true_x_in, double true_y_in, double true_heading_deg, double speed_in_s);

private:
    Rng rng_;
    GpsParams p_;
};

}  // namespace frostbyte::sim
