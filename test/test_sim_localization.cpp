#include <cmath>
#include <limits>
#include <sstream>
#include <string>

#include "config/robot_a.hpp"
#include "config/robot_b.hpp"
#include "core/units.hpp"
#include "doctest/doctest.h"
#include "estimation/localization.hpp"
#include "sim/json.hpp"
#include "sim/localization_sim.hpp"
#include "sim/world.hpp"

// D-25: Die Simulation rechnet die Pose mit derselben Localization wie der Roboter. Alle Zahlen sind Testwerte (Fixture),
// nicht die Schätzungen aus sim_params.json.
using namespace frostbyte::sim;

namespace {

const std::string fixtures = FB_TEST_FIXTURES;
constexpr double nan_v = std::numeric_limits<double>::quiet_NaN();

LocalizationSimParams sim_params() {
    LocalizationSimParams p;
    p.enabled = true;
    p.mount = frostbyte::TrackingGeometry{.parallel_y_in = 2.5, .perpendicular_x_in = -3.0};
    return p;
}

frostbyte::LocalizationConfig robot_config() {
    frostbyte::LocalizationConfig c = config::robot_b::localization;  // Schwellen wie am Roboter
    c.odometry.geometry = frostbyte::TrackingGeometry{nan_v, nan_v};  // wie heute am Roboter A: nicht gemessen
    c.odometry.drive.track_width_in = nan_v;
    return c;
}

// Wahre Bahn: Bogen (Radius 30 in) und Drehung auf der Stelle, Takt für Takt.
Pose truth_at(int k) {
    if (k <= 200) {
        const double th = frostbyte::deg_to_rad(0.45 * k);  // 90° in 200 Takten
        return Pose{30.0 * std::sin(th), 30.0 * (1.0 - std::cos(th)), 0.45 * k};
    }
    return Pose{30.0, 30.0, frostbyte::wrap_deg(90.0 + 1.2 * (k - 200))};
}

}  // namespace

TEST_CASE("sim_localization_config: nicht endliche Werte aus config/ ersetzt, endliche bleiben, Umrechnung neutral") {
    const frostbyte::LocalizationConfig c =
        sim_localization_config(robot_config(), sim_params(), 12.0, /*gps=*/false, 0.01);
    CHECK(c.odometry.geometry.parallel_y_in == 2.5);
    CHECK(c.odometry.geometry.perpendicular_x_in == -3.0);
    CHECK(c.odometry.drive.track_width_in == 12.0);
    CHECK(c.odometry.jump_in == config::robot_b::localization.odometry.jump_in);  // Schwellen aus config/
    CHECK(c.scale.parallel_sign == 1);
    CHECK(frostbyte::Localization(c).ready());

    frostbyte::LocalizationConfig finite = config::robot_b::localization;  // Roboter B: Geometrie aus CAD
    const frostbyte::LocalizationConfig d = sim_localization_config(finite, sim_params(), 12.0, false, 0.01);
    CHECK(d.odometry.geometry.parallel_y_in == config::robot_b::tracking_geometry.parallel_y_in);
    CHECK(d.odometry.drive.track_width_in == config::robot_b::track_width_in);

    const frostbyte::LocalizationConfig g = sim_localization_config(robot_config(), sim_params(), 12.0, true, 0.01);
    CHECK(g.gps.enabled);
    CHECK(g.gps.mount.x_in == 0.0);  // Sim-GPS misst am Drehmittelpunkt
    CHECK(frostbyte::Localization(g).ready());

    CHECK_THROWS(sim_localization_config(robot_config(), sim_params(), 12.0, false, 0.02));  // Takt passt nicht
}

TEST_CASE("Sensormodell ohne Rauschen: Localization folgt einer gekrümmten Bahn (Hebelarm und Vorzeichen stimmen)") {
    const LocalizationSimParams p = sim_params();
    TrackingSensorModel sensors(p, OdometryParams{}, /*noise_scale=*/0.0, /*seed=*/1);
    frostbyte::Localization loc(sim_localization_config(robot_config(), p, 12.0, false, 0.01));
    REQUIRE(loc.ready());
    double max_err_in = 0.0;
    double max_err_deg = 0.0;
    for (int k = 0; k <= 300; ++k) {
        const Pose t = truth_at(k);
        if (k > 0) {
            const Pose b = truth_at(k - 1);
            const double dth = frostbyte::deg_to_rad(frostbyte::wrap_deg(t.h_deg - b.h_deg));
            sensors.step(b, t, -dth * 6.0 + std::hypot(t.x_in - b.x_in, t.y_in - b.y_in),
                         dth * 6.0 + std::hypot(t.x_in - b.x_in, t.y_in - b.y_in));
        }
        const frostbyte::LocalizationInputs in = sensors.inputs(t.h_deg, frostbyte::GpsReading{}, k * 0.01);
        if (k == 0)
            loc.request_reset(frostbyte::Pose{t.x_in, t.y_in, t.h_deg});
        loc.update(in);
        max_err_in = std::max(max_err_in, std::hypot(loc.pose().x_in - t.x_in, loc.pose().y_in - t.y_in));
        max_err_deg = std::max(max_err_deg, std::fabs(frostbyte::wrap_deg(loc.pose().heading_deg - t.h_deg)));
    }
    REQUIRE(loc.started());
    CHECK_FALSE(loc.degraded());
    CHECK(max_err_in < 0.01);
    CHECK(max_err_deg < 1e-6);
}

TEST_CASE("Sensormodell: Ausfall ab einer Zeit macht genau diese Quelle ungültig") {
    LocalizationSimParams p = sim_params();
    p.fault = LocalizationFault{.sensor = FaultSensor::perpendicular, .from_s = 1.0};
    TrackingSensorModel sensors(p, OdometryParams{}, 0.0, 1);
    CHECK(sensors.inputs(0.0, {}, 0.99).perpendicular_valid);
    const frostbyte::LocalizationInputs in = sensors.inputs(0.0, {}, 1.0);
    CHECK_FALSE(in.perpendicular_valid);
    CHECK(in.parallel_valid);
    CHECK(in.imu_valid);
    CHECK(in.drive_valid);
}

TEST_CASE("load_localization_params: ohne Block aus, mit Block gelesen, Unsinn abgelehnt") {
    CHECK_FALSE(load_localization_params(parse_json(R"({"tracking": {}})")).enabled);
    const LocalizationSimParams p = load_localization_params(parse_json(R"({"lokalisierung": {
        "aktiv": true, "parallel_y_in": 1.5, "perpendicular_x_in": -2.0,
        "antriebsencoder": {"skalierung_fehler": 0.01, "sigma_in_pro_takt": 0.02},
        "ausfall": {"sensor": "parallel", "ab_s": 12.5}, "quelle": "test"}})"));
    CHECK(p.enabled);
    CHECK(p.mount.parallel_y_in == 1.5);
    CHECK(p.mount.perpendicular_x_in == -2.0);
    CHECK(p.drive_encoder.scale_error == 0.01);
    CHECK(p.drive_encoder.sigma_in_per_tick == 0.02);
    CHECK(p.fault.sensor == FaultSensor::parallel);
    CHECK(p.fault.from_s == 12.5);
    CHECK_THROWS(load_localization_params(parse_json(R"({"lokalisierung": {"aktiv": true, "parallel_y_in": 1.0,
        "perpendicular_x_in": 1.0, "antriebsencoder": {"skalierung_fehler": 0.0, "sigma_in_pro_takt": 0.0},
        "ausfall": {"sensor": "rad3", "ab_s": 1.0}}})")));
}

namespace {
// Roboter A fährt einen Bogen (links langsamer), dann steht er. Lokalisierung an, Werte aus der Fixture.
SimConfig arc_config(std::string noise = "none") {
    SimConfig cfg = load_config(fixtures + "/sim_params_min.json", fixtures + "/field_min.json",
                                fixtures + "/empty.route", fixtures + "/empty.route", noise);
    cfg.robot_a.sensors.localization = sim_params();
    cfg.robot_a.closed_loop = [](int t_ms, const Pose&) {
        return t_ms < 2000 ? std::make_pair(4.0, 6.0) : std::make_pair(0.0, 0.0);
    };
    return cfg;
}

std::string run_log(const SimConfig& cfg, std::uint64_t seed = 1) {
    std::ostringstream s, r;
    run_match(cfg, seed, s, r);
    return s.str();
}

double last_error_in(const std::string& log) {
    const std::string last = log.substr(log.rfind('\n', log.size() - 2) + 1);
    std::istringstream row(last);
    std::string c[12];
    for (auto& x : c)
        std::getline(row, x, ',');
    return std::hypot(std::stod(c[2]) - std::stod(c[9]), std::stod(c[3]) - std::stod(c[10]));
}

int count(const std::string& s, const std::string& what) {
    int n = 0;
    for (std::size_t p = s.find(what); p != std::string::npos; p = s.find(what, p + 1))
        ++n;
    return n;
}
}  // namespace

TEST_CASE("Simulation mit Lokalisierung, ohne Rauschen: Schätzpose = Wahrheit, kein Rückfall") {
    const std::string log = run_log(arc_config());
    CHECK(last_error_in(log) < 0.05);
    CHECK(count(log, "ODO:FALLBACK") == 0);
}

TEST_CASE("Simulation mit Lokalisierung: Querrad fällt aus -> genau ein Token im Log, Pose bleibt endlich") {
    SimConfig cfg = arc_config("realistic");
    cfg.robot_a.sensors.localization.fault = LocalizationFault{.sensor = FaultSensor::perpendicular, .from_s = 1.0};
    const std::string log = run_log(cfg);
    CHECK(count(log, "ODO:FALLBACK:PERPENDICULAR_INVALID") == 1);
    CHECK(count(log, "ODO:FALLBACK") == 1);
    CHECK(std::isfinite(last_error_in(log)));
    CHECK(count(log, "nan") == 0);
}

TEST_CASE("Simulation mit Lokalisierung: gleicher Seed = byte-gleiches Log, anderer Seed anders") {
    const SimConfig cfg = arc_config("realistic");
    CHECK(run_log(cfg, 3) == run_log(cfg, 3));
    CHECK(run_log(cfg, 3) != run_log(cfg, 4));
}

TEST_CASE("Lokalisierung an mit Fusion: GPS läuft über Localization (Token wie am Roboter), alter Pfad aus") {
    SimConfig cfg = arc_config("realistic");
    cfg.robot_a.sensors.fusion = {true, {3.0, 5.0, 20.0, 0.1, 0.0, 20}};
    const std::string log = run_log(cfg);
    CHECK(count(log, "GPS:") > 0);
    CHECK(last_error_in(log) < 2.0);
}

TEST_CASE("Schalter aus: byte-gleiches Log wie ohne Block (auch mit Einbaulage und Ausfall gesetzt)") {
    SimConfig without = load_config(fixtures + "/sim_params_min.json", fixtures + "/field_min.json",
                                    fixtures + "/empty.route", fixtures + "/empty.route");
    without.robot_a.closed_loop = [](int t_ms, const Pose&) {
        return t_ms < 2000 ? std::make_pair(4.0, 6.0) : std::make_pair(0.0, 0.0);
    };
    SimConfig off = without;
    off.robot_a.sensors.localization = sim_params();
    off.robot_a.sensors.localization.enabled = false;
    off.robot_a.sensors.localization.fault = LocalizationFault{.sensor = FaultSensor::parallel, .from_s = 1.0};
    off.robot_b.sensors.localization = off.robot_a.sensors.localization;
    CHECK(run_log(without, 5) == run_log(off, 5));
}

TEST_CASE("load_localization_params: aktiv false mit gesetztem Ausfall bleibt aus") {
    const LocalizationSimParams p = load_localization_params(parse_json(R"({"lokalisierung": {
        "aktiv": false, "parallel_y_in": 1.5, "perpendicular_x_in": -2.0,
        "antriebsencoder": {"skalierung_fehler": 0.01, "sigma_in_pro_takt": 0.02},
        "ausfall": {"sensor": "quer", "ab_s": 3.0}}})"));
    CHECK_FALSE(p.enabled);
}

// D-28: zweites Parallelrad in der Simulation (Testwerte).
namespace {
LocalizationSimParams with_par2(double y_in) {
    LocalizationSimParams p = sim_params();
    p.parallel2 = Parallel2SimParams{.enabled = true, .y_in = y_in};
    return p;
}

// D-19: zweite IMU in der Simulation (Testwerte, nicht die Schätzungen aus sim_params.json).
LocalizationSimParams with_imu2(double drift_deg_per_min, double sigma_deg) {
    LocalizationSimParams p = sim_params();
    p.imu2.enabled = true;
    p.imu2.imu = ImuParams{.drift_deg_per_min = drift_deg_per_min, .sigma_deg = sigma_deg};
    return p;
}
}  // namespace

TEST_CASE("load_localization_params: Block parallel2; Ausfall parallel2 ohne parallel2.aktiv abgelehnt") {
    const LocalizationSimParams p = load_localization_params(parse_json(R"({"lokalisierung": {
        "aktiv": true, "parallel_y_in": 4.0, "perpendicular_x_in": -2.0,
        "antriebsencoder": {"skalierung_fehler": 0.0, "sigma_in_pro_takt": 0.0},
        "ausfall": {"sensor": "parallel2", "ab_s": 1.0}, "parallel2": {"aktiv": true, "y_in": -4.0}}})"));
    CHECK(p.parallel2.enabled);
    CHECK(p.parallel2.y_in == -4.0);
    CHECK(p.fault.sensor == FaultSensor::parallel2);
    CHECK_THROWS(load_localization_params(parse_json(R"({"lokalisierung": {"aktiv": true, "parallel_y_in": 1.0,
        "perpendicular_x_in": 1.0, "antriebsencoder": {"skalierung_fehler": 0.0, "sigma_in_pro_takt": 0.0},
        "ausfall": {"sensor": "parallel2", "ab_s": 1.0}}})")));
}

TEST_CASE(
    "sim_localization_config: parallel2 folgt nur der Simulation (beide Richtungen), Lage aus config/ wenn endlich") {
    frostbyte::LocalizationConfig two = robot_config();
    two.parallel2 = frostbyte::ParallelPairConfig{.enabled = true, .y_in = nan_v};  // config/ mit 3 Rädern, Lage offen
    two.scale.parallel2_sign = 0;
    const frostbyte::LocalizationConfig off = sim_localization_config(two, sim_params(), 12.0, false, 0.01);
    CHECK_FALSE(off.parallel2.enabled);
    CHECK(frostbyte::Localization(off).ready());
    const frostbyte::LocalizationConfig on = sim_localization_config(two, with_par2(-4.0), 12.0, false, 0.01);
    CHECK(on.parallel2.enabled);
    CHECK(on.parallel2.y_in == -4.0);
    CHECK(on.scale.parallel2_sign == 1);
    CHECK(frostbyte::Localization(on).ready());
    two.parallel2.y_in = -3.5;  // gemessen: bleibt
    CHECK(sim_localization_config(two, with_par2(-4.0), 12.0, false, 0.01).parallel2.y_in == -3.5);
}

TEST_CASE("Simulation mit zwei Parallelrädern ohne Rauschen: Schätzpose = Wahrheit, kein Token") {
    SimConfig cfg = arc_config();
    cfg.robot_a.sensors.localization = with_par2(-4.0);
    const std::string log = run_log(cfg);
    CHECK(last_error_in(log) < 0.05);
    CHECK(count(log, "ODO:SINGLE") == 0);
    CHECK(count(log, "ODO:FALLBACK") == 0);
}

TEST_CASE("Simulation mit zwei Parallelrädern: Ausfall von Rad 2 -> genau ein ODO:SINGLE, kein ODO:FALLBACK") {
    SimConfig cfg = arc_config("realistic");
    cfg.robot_a.sensors.localization = with_par2(-4.0);
    cfg.robot_a.sensors.localization.fault = LocalizationFault{.sensor = FaultSensor::parallel2, .from_s = 1.0};
    const std::string log = run_log(cfg);
    CHECK(count(log, "ODO:SINGLE:PARALLEL2_INVALID") == 1);
    CHECK(count(log, "ODO:SINGLE") == 1);
    CHECK(count(log, "ODO:FALLBACK") == 0);
    const double single_in = last_error_in(run_log(arc_config("realistic")));
    CHECK(last_error_in(log) < single_in + 1.0);
    CHECK(run_log(cfg, 1) == log);
}

TEST_CASE("load_localization_params: Block imu2 gelesen; Ausfall imu2 ohne imu2.aktiv abgelehnt") {
    const LocalizationSimParams p = load_localization_params(parse_json(R"({"lokalisierung": {
        "aktiv": true, "parallel_y_in": 1.5, "perpendicular_x_in": -2.0,
        "antriebsencoder": {"skalierung_fehler": 0.01, "sigma_in_pro_takt": 0.02},
        "ausfall": {"sensor": "imu2", "ab_s": 2.0},
        "imu2": {"aktiv": true, "drift_deg_pro_min": 3.0, "sigma_deg": 0.2}}})"));
    CHECK(p.imu2.enabled);
    CHECK(p.imu2.imu.drift_deg_per_min == 3.0);
    CHECK(p.imu2.imu.sigma_deg == 0.2);
    CHECK(p.fault.sensor == FaultSensor::imu2);
    CHECK_FALSE(load_localization_params(parse_json(R"({"lokalisierung": {"aktiv": true, "parallel_y_in": 1.0,
        "perpendicular_x_in": 1.0, "antriebsencoder": {"skalierung_fehler": 0.0, "sigma_in_pro_takt": 0.0}}})"))
                    .imu2.enabled);
    CHECK_THROWS(load_localization_params(parse_json(R"({"lokalisierung": {"aktiv": true, "parallel_y_in": 1.0,
        "perpendicular_x_in": 1.0, "antriebsencoder": {"skalierung_fehler": 0.0, "sigma_in_pro_takt": 0.0},
        "ausfall": {"sensor": "imu2", "ab_s": 1.0}}})")));
    CHECK_THROWS(load_localization_params(parse_json(R"({"lokalisierung": {"aktiv": true, "parallel_y_in": 1.0,
        "perpendicular_x_in": 1.0, "antriebsencoder": {"skalierung_fehler": 0.0, "sigma_in_pro_takt": 0.0},
        "imu2": {"aktiv": true, "drift_deg_pro_min": -1.0, "sigma_deg": 0.0}}})")));
}

TEST_CASE("sim_localization_config: imu2.aktiv schaltet die zweite IMU ein, Schwelle aus config/") {
    const frostbyte::LocalizationConfig off = sim_localization_config(robot_config(), sim_params(), 12.0, false, 0.01);
    CHECK_FALSE(off.imu2.enabled);
    const frostbyte::LocalizationConfig on =
        sim_localization_config(robot_config(), with_imu2(0, 0), 12.0, false, 0.01);
    CHECK(on.imu2.enabled);
    CHECK(on.scale.imu2_sign == 1);
    CHECK(on.imu2.disagree_deg == config::robot_b::localization.imu2.disagree_deg);
    CHECK(frostbyte::Localization(on).ready());
}

TEST_CASE("Sensormodell: zweite IMU hat einen eigenen Zufallsstrom; ohne imu2 ungültig und ohne Wirkung") {
    TrackingSensorModel none(sim_params(), OdometryParams{}, 1.0, 7);
    none.measure_imu2(30.0, 1.0);
    CHECK_FALSE(none.inputs(0.0, {}, 1.0).imu2_valid);

    const ImuParams noisy{.drift_deg_per_min = 0.0, .sigma_deg = 1.0};
    TrackingSensorModel sensors(with_imu2(0.0, 1.0), OdometryParams{}, 1.0, 7);
    ImuModel first(noisy, 1.0, 7);  // so legt world.cpp die erste IMU an (Seed des Roboters)
    int differ = 0;
    for (int k = 0; k < 20; ++k) {
        sensors.measure_imu2(30.0, k * 0.01);
        const double h2 = sensors.inputs(0.0, {}, k * 0.01).imu2_heading_deg;
        CHECK(std::fabs(h2 - 30.0) < 6.0);
        differ += h2 != first.measure_deg(30.0, k * 0.01);
    }
    CHECK(differ == 20);
    CHECK(sensors.inputs(0.0, {}, 0.2).imu2_valid);
}

TEST_CASE("Simulation mit zwei IMUs: Ausfall der zweiten -> genau ein IMU:SINGLE, kein ODO:FALLBACK") {
    SimConfig cfg = arc_config("realistic");
    cfg.robot_a.sensors.localization = with_imu2(1.0, 0.05);
    cfg.robot_a.sensors.localization.fault = LocalizationFault{.sensor = FaultSensor::imu2, .from_s = 1.0};
    const std::string log = run_log(cfg);
    CHECK(count(log, "IMU:SINGLE:IMU2_INVALID") == 1);
    CHECK(count(log, "IMU:SINGLE") == 1);
    CHECK(count(log, "ODO:FALLBACK") == 0);
    // Pose so gut wie mit einer IMU (das Fixture-Rauschen "realistic" ergibt dort selbst einige Zoll)
    const double single_in = last_error_in(run_log(arc_config("realistic")));
    CHECK(last_error_in(log) < single_in + 1.0);
    CHECK(run_log(cfg, 1) == log);  // gleicher Seed = byte-gleich
}

TEST_CASE("Simulation mit zwei IMUs ohne Rauschen: Schätzpose = Wahrheit, kein Token") {
    SimConfig cfg = arc_config();
    cfg.robot_a.sensors.localization = with_imu2(0.0, 0.0);
    const std::string log = run_log(cfg);
    CHECK(last_error_in(log) < 0.05);
    CHECK(count(log, "IMU:SINGLE") == 0);
    CHECK(count(log, "ODO:FALLBACK") == 0);
}

TEST_CASE("sim_localization_config: imu2 folgt nur der Simulation (config/ mit zwei IMUs, Simulation mit einer)") {
    frostbyte::LocalizationConfig two = robot_config();
    two.imu2.enabled = true;  // wie config/ mit imu_count = 2
    two.scale.imu2_sign = 0;  // dort noch nicht gemessen
    const frostbyte::LocalizationConfig c = sim_localization_config(two, sim_params(), 12.0, false, 0.01);
    CHECK_FALSE(c.imu2.enabled);
    CHECK(frostbyte::Localization(c).ready());
    const frostbyte::LocalizationConfig d = sim_localization_config(two, with_imu2(0, 0), 12.0, false, 0.01);
    CHECK(d.imu2.enabled);
    CHECK(frostbyte::Localization(d).ready());
}

TEST_CASE("Simulation mit zwei IMUs und zwei Parallelrädern ohne Rauschen: Schätzpose = Wahrheit, kein Token") {
    SimConfig cfg = arc_config();
    cfg.robot_a.sensors.localization = with_par2(-4.0);
    cfg.robot_a.sensors.localization.imu2 = with_imu2(0.0, 0.0).imu2;
    const std::string log = run_log(cfg);
    CHECK(last_error_in(log) < 0.05);
    CHECK(count(log, "IMU:SINGLE") == 0);
    CHECK(count(log, "ODO:SINGLE") == 0);
    CHECK(count(log, "ODO:FALLBACK") == 0);
}

TEST_CASE("Simulation mit beiden Paaren: Ausfall der zweiten IMU und Ausfall von Rad 2 unabhängig, je ein Token") {
    for (const FaultSensor f : {FaultSensor::imu2, FaultSensor::parallel2}) {
        SimConfig cfg = arc_config("realistic");
        cfg.robot_a.sensors.localization = with_par2(-4.0);
        cfg.robot_a.sensors.localization.imu2 = with_imu2(1.0, 0.05).imu2;
        cfg.robot_a.sensors.localization.fault = LocalizationFault{.sensor = f, .from_s = 1.0};
        const std::string log = run_log(cfg);
        CHECK(count(log, "IMU:SINGLE") == (f == FaultSensor::imu2 ? 1 : 0));
        CHECK(count(log, "ODO:SINGLE") == (f == FaultSensor::parallel2 ? 1 : 0));
        CHECK(count(log, "ODO:FALLBACK") == 0);
    }
}
