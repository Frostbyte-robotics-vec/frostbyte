#pragma once

#include <cstdint>
#include <optional>

#include "estimation/localization.hpp"
#include "sim/drive.hpp"
#include "sim/json.hpp"
#include "sim/sensor_models.hpp"

// D-25 (ADR-053-Nachtrag): Die Simulation rechnet die Pose mit derselben Localization wie der Roboter. Hier stehen die
// Sensormodelle dafür (Parallelrad, Querrad mit Versatz zur Drehmitte, Antriebsencoder links/rechts) und die Umrechnung der
// config/-Werte für die Simulation. Ohne Block roboter.<name>.sensoren.lokalisierung (oder mit aktiv = false) bleibt alles
// wie vorher (byte-gleiche Logs).
namespace frostbyte::sim {

// FaultSensor, LocalizationFault, LocalizationSimParams: in sim/sensor_models.hpp (Teil von SensorParams).

// Liest den optionalen Block "lokalisierung" aus roboter.<name>.sensoren. Fehlt er: aus. Wirft bei Unsinn.
LocalizationSimParams load_localization_params(const Json& sensoren);

// LocalizationConfig für die Simulation: Schwellen und Fusionswerte aus config/ (wie am Roboter). Nicht endliche Felder
// (nicht gemessen, TODO(HW)) ersetzt die Simulation durch ihre Modellwerte (Einbaulage, Spurbreite): die Software kennt die
// Einbaulage dann genau. Endliche Werte aus config/ bleiben. Die Umrechnung Grad -> Zoll braucht die Simulation nicht (sie
// liefert Zoll), deshalb neutral (1, Vorzeichen +1). GPS am Drehmittelpunkt (Einbaulage 0), an/aus wie fusion.aktiv. Zweite IMU an/aus wie lokalisierung.imu2.aktiv (D-19).
// Wirft, wenn cycle_s nicht zum Steuertakt der Simulation passt.
LocalizationConfig sim_localization_config(const LocalizationConfig& robot, const LocalizationSimParams& p,
                                           double track_width_in, bool gps_enabled, double cycle_s);

// Tracking-Räder und Antriebsencoder. Je Rad ein OdometryModel (Rauschen aus sensoren.tracking bzw. antriebsencoder) mit
// eigenem Zufallsstrom; die übrigen Ströme der Simulation werden nicht berührt.
class TrackingSensorModel {
public:
    TrackingSensorModel(const LocalizationSimParams& p, const OdometryParams& tracking, double noise_scale,
                        std::uint64_t seed);

    // Ein Steuertakt: wahre Pose vorher/nachher und Weg der Antriebsseiten in diesem Takt.
    void step(const Pose& before, const Pose& after, double dleft_in, double dright_in);

    // Zweite IMU (nur mit imu2.aktiv): misst die wahre Blickrichtung dieses Takts; ohne imu2 ohne Wirkung (kein Zufall).
    void measure_imu2(double true_heading_deg, double t_s);

    // Rohwerte für Localization; imu_deg schon gemessen (ImuModel), gps schon am Drehmittelpunkt. Ausfall nach t_s.
    LocalizationInputs inputs(double imu_deg, const GpsReading& gps, double t_s) const;

private:
    LocalizationSimParams p_;
    OdometryModel parallel_;
    OdometryModel perpendicular_;
    OdometryModel left_;
    OdometryModel right_;
    std::optional<OdometryModel> parallel2_;  // D-28, nur mit parallel2.aktiv
    std::optional<ImuModel> imu2_;
    double imu2_deg_ = 0.0;
};

}  // namespace frostbyte::sim
