// D-16: Bremsmodi im Fahrmodell und Bremswunsch der Simulation. Testwerte, nicht aus sim/sim_params.json.
#include <cmath>
#include <sstream>
#include <stdexcept>
#include <string>

#include "doctest/doctest.h"
#include "sim/drive.hpp"
#include "sim/gains.hpp"
#include "sim/json.hpp"
#include "sim/world.hpp"

using namespace frostbyte::sim;
using frostbyte::DriveBrake;

namespace {

DriveParams params() {
    DriveParams p{0.6, 0.2, 0.04, 12.0, 1.0, 12.0, 12.6, 386.1};
    p.coast_kv_anteil = 0.1;
    p.hold_a_in_s2 = 300.0;
    return p;
}

// Auf 30 in/s bringen, dann mit Bremsmodus auslaufen lassen; Auslaufweg in Zoll.
double rollout(DriveBrake mode, bool request = true, DriveParams p = params()) {
    DriveModel m(p, Pose{0, 0, 0});
    for (int i = 0; i < 2000 && m.links_in_s() < 30.0; ++i)
        m.step(0.001, 7.0, 7.0);
    REQUIRE(m.links_in_s() >= 30.0);
    const double x0 = m.pose().x_in;
    for (int i = 0; i < 3000; ++i)
        m.step(0.001, 0.0, 0.0, request ? mode : DriveBrake::off);
    CHECK(m.links_in_s() == 0.0);
    return m.pose().x_in - x0;
}

}  // namespace

TEST_CASE("Bremsmodi: off = brake = heutiges 0 V, coast rollt weiter, hold steht am schnellsten") {
    const double off = rollout(DriveBrake::off);
    const double brake = rollout(DriveBrake::brake);
    const double coast = rollout(DriveBrake::coast);
    const double hold = rollout(DriveBrake::hold);
    CHECK(brake == off);
    CHECK(coast > 2.0 * off);
    CHECK(hold < off);
    CHECK(hold == doctest::Approx(30.0 * 30.0 / (2.0 * 300.0)).epsilon(0.05));  // v² / 2a
}

TEST_CASE("Bremsmodi: hold ist durch die Haftung begrenzt (mu·g)") {
    DriveParams p = params();
    p.hold_a_in_s2 = 1e6;
    p.mu = 0.5;
    CHECK(rollout(DriveBrake::hold, true, p) == doctest::Approx(30.0 * 30.0 / (2.0 * 0.5 * 386.1)).epsilon(0.05));
}

TEST_CASE("Bremsmodi: fehlender Wert für coast/hold wird gemeldet, nicht geraten") {
    DriveParams p = params();
    p.hold_a_in_s2 = std::nan("");
    DriveModel m(p, Pose{0, 0, 0});
    m.step(0.001, 6.0, 6.0);
    CHECK_THROWS_AS(m.step(0.001, 0.0, 0.0, DriveBrake::hold), std::runtime_error);
}

TEST_CASE("Bremsmodi: bremse-Block in sim_params ist optional") {
    const Json base = parse_json(R"({"welt": {"g_in_s2": 386.1}, "roboter": {"stacker": {
        "antrieb": {"kS_V": 1, "kV_V_per_in_s": 0.2, "kA_V_per_in_s2": 0.04, "spurbreite_in": 12, "mu": 1,
                    "motor_max_V": 12}, "akku": {"spannung_V": 12.6}}}})");
    const DriveParams none = load_drive_params(base, "stacker");
    CHECK(std::isnan(none.coast_kv_anteil));
    CHECK(std::isnan(none.hold_a_in_s2));
    const Json with = parse_json(R"({"welt": {"g_in_s2": 386.1}, "roboter": {"stacker": {
        "antrieb": {"kS_V": 1, "kV_V_per_in_s": 0.2, "kA_V_per_in_s2": 0.04, "spurbreite_in": 12, "mu": 1,
                    "motor_max_V": 12}, "akku": {"spannung_V": 12.6},
        "bremse": {"coast_kv_anteil": 0.1, "hold_a_in_s2": 250, "quelle": "test"}}}})");
    const DriveParams p = load_drive_params(with, "stacker");
    CHECK(p.coast_kv_anteil == doctest::Approx(0.1));
    CHECK(p.hold_a_in_s2 == doctest::Approx(250.0));
}

TEST_CASE("Gains: drive.brake_mode setzt den Bremsmodus, falsche Werte werden gemeldet") {
    RouteControl s, r;
    CHECK(s.drive_brake == DriveBrake::off);
    apply_gains(parse_json(R"({"stacker": {"drive": {"brake_mode": "hold"}}})"), s, r);
    CHECK(s.drive_brake == DriveBrake::hold);
    CHECK(r.drive_brake == DriveBrake::off);
    CHECK_THROWS_AS(apply_gains(parse_json(R"({"stacker": {"drive": {"brake_mode": "stop"}}})"), s, r),
                    std::runtime_error);
    CHECK_THROWS_AS(apply_gains(parse_json(R"({"stacker": {"drive": {"brake_mode": 1}}})"), s, r), std::runtime_error);
    CHECK_THROWS_AS(apply_gains(parse_json(R"({"stacker": {"drive": {"mode": "hold"}}})"), s, r), std::runtime_error);
}

TEST_CASE("Welt: Bremswunsch nach goto bremst je Modus; off ändert nichts") {
    const std::string fx = FB_TEST_FIXTURES;
    const auto run = [&](DriveBrake mode) {
        SimConfig cfg = load_config(fx + "/sim_params_brake.json", fx + "/field_drive.json", fx + "/drive_short.route",
                                    fx + "/empty.route", "none");
        cfg.stacker.control.motion.max_volts = 12.0;
        cfg.stacker.control.motion.move_tol_in = 1.0;
        cfg.stacker.control.motion.settle_s = 0.0;  // „done“ bei voller Fahrt: der Unterschied liegt nur im Bremsen
        cfg.stacker.control.lateral = {1.0, 0.0, 0.0, 0.0, 2.0, 12.0};
        cfg.stacker.control.angular = {0.15, 0.0, 0.0, 0.0, 2.0, 12.0};
        cfg.stacker.control.drive_brake = mode;
        std::ostringstream s, r;
        run_match(cfg, 1, s, r);
        return s.str();
    };
    const auto last_true_x = [](const std::string& csv) {
        const std::string last = csv.substr(csv.rfind('\n', csv.size() - 2) + 1);
        std::stringstream ss(last);
        std::string cell;
        for (int i = 0; i < 10; ++i)
            std::getline(ss, cell, ',');
        return std::stod(cell);
    };
    const std::string off = run(DriveBrake::off);
    CHECK(run(DriveBrake::brake) == off);  // brake = heutiges 0 V
    const double x_off = last_true_x(off);
    CHECK(last_true_x(run(DriveBrake::coast)) > x_off + 0.5);
    CHECK(last_true_x(run(DriveBrake::hold)) < x_off - 0.1);
}
