#include <cmath>
#include <limits>
#include <sstream>
#include <string>
#include <vector>

#include "doctest/doctest.h"
#include "sim/distance_model.hpp"
#include "sim/json.hpp"
#include "sim/localization_sim.hpp"
#include "sim/route_parser.hpp"
#include "sim/world.hpp"

// D-21: Distanz-Sensormodell der Simulation und Wand-Reset im ganzen Lauf. Testwerte, nicht die Schätzungen aus sim_params.json.
using namespace frostbyte::sim;
using frostbyte::DistanceConfig;
using frostbyte::DistanceMount;
using frostbyte::DistanceSide;

namespace {

const std::string fixtures = FB_TEST_FIXTURES;
constexpr double nan_v = std::numeric_limits<double>::quiet_NaN();

DistanceSimParams params(double sigma = 0.0, double dropout = 0.0) {
    DistanceSimParams p;
    p.enabled = true;
    p.max_range_in = 60.0;
    p.sigma_in = sigma;
    p.dropout_fraction = dropout;
    p.mount[0] = DistanceMount{nan_v, nan_v, nan_v};
    p.mount[1] = DistanceMount{nan_v, nan_v, nan_v};
    p.mount[2] = DistanceMount{nan_v, nan_v, nan_v};
    p.mount[3] = DistanceMount{0.0, -5.0, -90.0};  // rechts
    return p;
}

int count(const std::string& s, const std::string& what) {
    int n = 0;
    for (std::size_t p = s.find(what); p != std::string::npos; p = s.find(what, p + 1))
        ++n;
    return n;
}

}  // namespace

TEST_CASE("ray_distance_in: Wände, Kreis, gedrehtes Rechteck; eigener Körper zählt nicht") {
    CHECK(ray_distance_in(0.0, 0.0, 0.0, 50.0, {}, {}) == doctest::Approx(50.0));
    CHECK(ray_distance_in(10.0, 0.0, 180.0, 50.0, {}, {}) == doctest::Approx(60.0));
    CHECK(ray_distance_in(0.0, 0.0, 45.0, 50.0, {}, {}) == doctest::Approx(50.0 * std::sqrt(2.0)));
    CHECK(ray_distance_in(0.0, 0.0, 0.0, 50.0, {Circle{20.0, 0.0, 2.0}}, {}) == doctest::Approx(18.0));
    CHECK(ray_distance_in(0.0, 0.0, 0.0, 50.0, {Circle{20.0, 5.0, 2.0}}, {}) == doctest::Approx(50.0));  // daneben
    CHECK(ray_distance_in(0.0, 0.0, -90.0, 50.0, {}, {Box{0.0, -30.0, 10.0, 4.0, 0.0}}) == doctest::Approx(28.0));
    CHECK(ray_distance_in(0.0, 0.0, -90.0, 50.0, {}, {Box{0.0, -30.0, 10.0, 4.0, 90.0}}) == doctest::Approx(25.0));
    CHECK(ray_distance_in(0.0, 0.0, 0.0, 50.0, {}, {Box{0.0, 0.0, 10.0, 10.0, 0.0}}) == doctest::Approx(50.0));
}

TEST_CASE("DistanceModel: ohne Rauschen exakt, nur verbaute Seiten, Reichweite und Aussetzer") {
    DistanceModel m(params(), 1.0, 1);
    CHECK(m.present(DistanceSide::right));
    CHECK_FALSE(m.present(DistanceSide::front));
    const Pose p{0.0, 0.0, 0.0};
    const frostbyte::hal::DistanceReading r = m.measure(DistanceSide::right, p, 50.0, {}, {});
    REQUIRE(r.valid);
    CHECK(r.distance_in == doctest::Approx(45.0));
    CHECK_FALSE(m.measure(DistanceSide::front, p, 50.0, {}, {}).valid);
    CHECK_FALSE(m.measure(DistanceSide::right, Pose{0.0, 40.0, 0.0}, 50.0, {}, {}).valid);  // 85 in > 60
    DistanceSimParams disabled = params();
    disabled.enabled = false;
    CHECK_FALSE(DistanceModel(disabled, 1.0, 1).present(DistanceSide::right));
    DistanceModel drop(params(0.0, 1.0), 1.0, 1);
    CHECK_FALSE(drop.measure(DistanceSide::right, p, 50.0, {}, {}).valid);
    DistanceModel noisy(params(0.5), 1.0, 1);
    double sum = 0.0, sq = 0.0;
    for (int i = 0; i < 400; ++i) {
        const double d = noisy.measure(DistanceSide::right, p, 50.0, {}, {}).distance_in - 45.0;
        sum += d;
        sq += d * d;
    }
    CHECK(std::fabs(sum / 400.0) < 0.1);
    CHECK(std::sqrt(sq / 400.0) == doctest::Approx(0.5).epsilon(0.2));
}

TEST_CASE("load_distance_params und sim_distance_config") {
    const DistanceSimParams none = load_distance_params(parse_json(R"({"imu": {}})"));
    CHECK_FALSE(none.enabled);
    CHECK_FALSE(frostbyte::distance_mount_valid(none.mount[0]));
    const DistanceSimParams p = load_distance_params(parse_json(R"({"distanz": {"aktiv": true, "reichweite_in": 70,
        "sigma_in": 0.2, "aussetzer_anteil": 0.1, "einbau": {"links": {"x_in": 1, "y_in": 6, "winkel_deg": 90}}}})"));
    CHECK(p.enabled);
    CHECK(p.max_range_in == 70.0);
    CHECK(p.mount[2].y_in == 6.0);
    CHECK_FALSE(frostbyte::distance_mount_valid(p.mount[3]));
    CHECK_THROWS(load_distance_params(parse_json(R"({"distanz": {"aktiv": true, "reichweite_in": 70, "sigma_in": -1,
        "aussetzer_anteil": 0.1, "einbau": {}}})")));

    DistanceConfig robot;
    robot.mount[2] = DistanceMount{nan_v, nan_v, 90.0};  // nicht gemessen -> Modellwert
    robot.mount[0] = DistanceMount{9.0, 0.0, 0.0};       // gemessen -> bleibt
    const DistanceConfig c = sim_distance_config(robot, p);
    CHECK(c.mount[2].y_in == 6.0);
    CHECK(c.mount[0].x_in == 9.0);
}

namespace {
// Roboter A steht bei (0, -40) mit Blick +x, rechter Sensor sieht die untere Wand (Feld 144: Wand bei -72). Lokalisierung an.
SimConfig wall_config(bool robot_b_in_the_way) {
    SimConfig cfg = load_config(fixtures + "/sim_params_min.json", fixtures + "/field_min.json",
                                fixtures + "/empty.route", fixtures + "/empty.route", "none");
    LocalizationSimParams lp;
    lp.enabled = true;
    lp.mount = frostbyte::TrackingGeometry{.parallel_y_in = 2.5, .perpendicular_x_in = -3.0};
    cfg.robot_a.sensors.localization = lp;
    cfg.robot_a.sensors.distance = params();
    cfg.robot_a.start = Pose{0.0, -40.0, 0.0};
    RouteNames names;
    const RouteResult r = parse_route(
        "start pose x=0 y=-40 h=0\nwall_reset right timeout=1\nwall_reset front timeout=1\n"
        "end hold\n",
        names);
    REQUIRE(r.ok());
    cfg.robot_a.cmds = r.cmds;
    cfg.robot_b.cmds.clear();
    cfg.robot_b.start.reset();
    if (robot_b_in_the_way)
        cfg.robot_b.start = Pose{0.0, -60.0, 0.0};  // Roboter B zwischen Roboter A und Wand
    return cfg;
}

std::string robot_a_log(const SimConfig& cfg) {
    std::ostringstream s, r;
    run_match(cfg, 1, s, r);
    return s.str();
}
}  // namespace

TEST_CASE("Simulation: wall_reset mit Distanzmodell -> angenommen; Roboter B im Strahl -> JUMP; vorn ohne Sensor") {
    const std::string free_log = robot_a_log(wall_config(false));
    CHECK(count(free_log, "WALL:ACCEPTED:Y:") == 1);
    CHECK(count(free_log, "WALL:REJECTED:NO_SENSOR") == 1);  // front: kein Sensor im Modell, config/ NaN
    const std::string blocked = robot_a_log(wall_config(true));
    CHECK(count(blocked, "WALL:REJECTED:JUMP") == 1);
    CHECK(count(blocked, "WALL:ACCEPTED") == 0);
    // gleicher Seed = byte-gleich
    CHECK(robot_a_log(wall_config(false)) == free_log);
}

TEST_CASE("Simulation: wall_reset ohne Lokalisierung -> NO_LOCALIZATION") {
    SimConfig cfg = wall_config(false);
    cfg.robot_a.sensors.localization.enabled = false;
    CHECK(count(robot_a_log(cfg), "WALL:REJECTED:NO_LOCALIZATION") == 2);
}
