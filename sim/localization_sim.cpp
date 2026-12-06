#include "sim/localization_sim.hpp"

#include <cmath>
#include <stdexcept>
#include <string>

#include "core/units.hpp"
#include "sim/rng.hpp"

namespace frostbyte::sim {

namespace {

// Eigene Ströme der Lokalisierung (D-25); odometry/imu/gps (1–3) in sensor_models.cpp bleiben unberührt.
// 8 = zweite IMU (D-19), 9 = Distanzsensoren (D-21), 10 = zweites Parallelrad (D-28).
enum LocStream : std::uint64_t {
    parallel_id = 4,
    perpendicular_id = 5,
    left_id = 6,
    right_id = 7,
    imu2_id = 8,
    parallel2_id = 10
};

std::uint64_t sub_seed(std::uint64_t seed, LocStream id) { return Rng(seed ^ (id * 0xD1B54A32D192ED03ull)).next(); }

double number(const Json& obj, const char* key) {
    const double v = obj.at(key).as_number();
    if (!std::isfinite(v))
        throw std::runtime_error(std::string("sim_params lokalisierung: ") + key + " ist nicht endlich");
    return v;
}

double non_negative(const Json& obj, const char* key) {
    const double v = number(obj, key);
    if (v < 0.0)
        throw std::runtime_error(std::string("sim_params lokalisierung: ") + key + " darf nicht negativ sein");
    return v;
}

FaultSensor fault_sensor(const std::string& s) {
    if (s == "parallel")
        return FaultSensor::parallel;
    if (s == "quer")
        return FaultSensor::perpendicular;
    if (s == "imu")
        return FaultSensor::imu;
    if (s == "antrieb")
        return FaultSensor::drive;
    if (s == "imu2")
        return FaultSensor::imu2;
    if (s == "parallel2")
        return FaultSensor::parallel2;
    throw std::runtime_error(
        "sim_params lokalisierung.ausfall.sensor: parallel, parallel2, quer, imu, imu2 oder antrieb, nicht " + s);
}

double finite_or(double v, double fallback) { return std::isfinite(v) ? v : fallback; }

}  // namespace

LocalizationSimParams load_localization_params(const Json& sensoren) {
    LocalizationSimParams p;
    const Json* b = sensoren.find("lokalisierung");
    if (!b)
        return p;
    p.enabled = b->at("aktiv").as_bool();
    p.mount.parallel_y_in = number(*b, "parallel_y_in");
    p.mount.perpendicular_x_in = number(*b, "perpendicular_x_in");
    const Json& e = b->at("antriebsencoder");
    p.drive_encoder.scale_error = non_negative(e, "skalierung_fehler");
    p.drive_encoder.sigma_in_per_tick = non_negative(e, "sigma_in_pro_takt");
    if (const Json* f = b->find("ausfall")) {
        p.fault.sensor = fault_sensor(f->at("sensor").as_string());
        p.fault.from_s = non_negative(*f, "ab_s");
    }
    if (const Json* i = b->find("imu2")) {
        p.imu2.enabled = i->at("aktiv").as_bool();
        p.imu2.imu.drift_deg_per_min = non_negative(*i, "drift_deg_pro_min");
        p.imu2.imu.sigma_deg = non_negative(*i, "sigma_deg");
    }
    if (p.fault.sensor == FaultSensor::imu2 && !p.imu2.enabled)
        throw std::runtime_error("sim_params lokalisierung.ausfall.sensor imu2 braucht imu2.aktiv");
    if (const Json* q = b->find("parallel2")) {
        p.parallel2.enabled = q->at("aktiv").as_bool();
        p.parallel2.y_in = number(*q, "y_in");
    }
    if (p.fault.sensor == FaultSensor::parallel2 && !p.parallel2.enabled)
        throw std::runtime_error("sim_params lokalisierung.ausfall.sensor parallel2 braucht parallel2.aktiv");
    return p;
}

LocalizationConfig sim_localization_config(const LocalizationConfig& robot, const LocalizationSimParams& p,
                                           double track_width_in, bool gps_enabled, double cycle_s) {
    if (std::fabs(robot.cycle_s - cycle_s) > 1e-9)
        throw std::runtime_error("lokalisierung: cycle_s in config/ passt nicht zum Steuertakt der Simulation");
    LocalizationConfig c = robot;
    c.scale = SensorScale{.tracking_wheel_diameter_in = 1.0,
                          .drive_wheel_diameter_in = 1.0,
                          .drive_wheel_per_motor_rev = 1.0,
                          .parallel_sign = 1,
                          .perpendicular_sign = 1,
                          .imu_sign = 1,
                          .parallel2_sign = 1,
                          .imu2_sign = 1};
    c.odometry.geometry.parallel_y_in = finite_or(robot.odometry.geometry.parallel_y_in, p.mount.parallel_y_in);
    c.odometry.geometry.perpendicular_x_in =
        finite_or(robot.odometry.geometry.perpendicular_x_in, p.mount.perpendicular_x_in);
    c.odometry.drive.track_width_in = finite_or(robot.odometry.drive.track_width_in, track_width_in);
    c.gps.enabled = gps_enabled;
    c.gps.mount = GpsMount{};
    // D-19: zweite IMU an/aus nur über die Simulation (wie GPS über fusion.aktiv); Vorzeichen neutral, Schwelle aus config/.
    c.imu2.enabled = p.imu2.enabled;
    // D-28: zweites Parallelrad an/aus nur über die Simulation; Lage aus config/, solange endlich, sonst Modellwert.
    c.parallel2.enabled = p.parallel2.enabled;
    c.parallel2.y_in = finite_or(robot.parallel2.y_in, p.parallel2.y_in);
    return c;
}

TrackingSensorModel::TrackingSensorModel(const LocalizationSimParams& p, const OdometryParams& tracking,
                                         double noise_scale, std::uint64_t seed)
    : p_(p),
      parallel_(tracking, noise_scale, sub_seed(seed, parallel_id)),
      perpendicular_(tracking, noise_scale, sub_seed(seed, perpendicular_id)),
      left_(p.drive_encoder, noise_scale, sub_seed(seed, left_id)),
      right_(p.drive_encoder, noise_scale, sub_seed(seed, right_id)) {
    if (p.parallel2.enabled)
        parallel2_.emplace(tracking, noise_scale, sub_seed(seed, parallel2_id));
    if (p.imu2.enabled)
        imu2_.emplace(p.imu2.imu, noise_scale, sub_seed(seed, imu2_id));
}

void TrackingSensorModel::measure_imu2(double true_heading_deg, double t_s) {
    if (imu2_)
        imu2_deg_ = imu2_->measure_deg(true_heading_deg, t_s);
}

void TrackingSensorModel::step(const Pose& before, const Pose& after, double dleft_in, double dright_in) {
    // Bewegung im Roboter-System (Richtung der Taktmitte); Räder abseits der Drehmitte messen den Bogen mit
    // (gleiche Konvention wie TrackingOdometry: Parallelrad -θ·y, Querrad +θ·x).
    const double dth_deg = wrap_deg(after.h_deg - before.h_deg);
    const double dth = deg_to_rad(dth_deg);
    const double hm = deg_to_rad(before.h_deg) + dth / 2.0;
    const double dx = after.x_in - before.x_in;
    const double dy = after.y_in - before.y_in;
    const double forward = std::cos(hm) * dx + std::sin(hm) * dy;
    const double lateral = -std::sin(hm) * dx + std::cos(hm) * dy;
    parallel_.step(forward - dth * p_.mount.parallel_y_in);
    if (parallel2_)
        parallel2_->step(forward - dth * p_.parallel2.y_in);
    perpendicular_.step(lateral + dth * p_.mount.perpendicular_x_in);
    left_.step(dleft_in);
    right_.step(dright_in);
}

LocalizationInputs TrackingSensorModel::inputs(double imu_deg, const GpsReading& gps, double t_s) const {
    const bool failed = p_.fault.sensor != FaultSensor::none && t_s >= p_.fault.from_s;
    LocalizationInputs in;
    in.left_in = left_.measured_in();
    in.right_in = right_.measured_in();
    in.drive_valid = !(failed && p_.fault.sensor == FaultSensor::drive);
    in.parallel_in = parallel_.measured_in();
    in.parallel_valid = !(failed && p_.fault.sensor == FaultSensor::parallel);
    in.parallel2_in = parallel2_ ? parallel2_->measured_in() : 0.0;
    in.parallel2_valid = parallel2_.has_value() && !(failed && p_.fault.sensor == FaultSensor::parallel2);
    in.perpendicular_in = perpendicular_.measured_in();
    in.perpendicular_valid = !(failed && p_.fault.sensor == FaultSensor::perpendicular);
    in.imu_heading_deg = imu_deg;
    in.imu_valid = !(failed && p_.fault.sensor == FaultSensor::imu);
    in.imu2_heading_deg = imu2_deg_;
    in.imu2_valid = imu2_.has_value() && !(failed && p_.fault.sensor == FaultSensor::imu2);
    in.gps = gps;
    return in;
}

}  // namespace frostbyte::sim
