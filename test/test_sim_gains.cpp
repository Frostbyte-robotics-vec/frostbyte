// SIM-52: Reglerwerte der Simulation zur Laufzeit überschreiben (frostbyte_sim --gains, ADR-052-Nachtrag).
// Ausgangswerte sind eigene Testwerte, nicht config/ (Tests hängen nicht von Roboterwerten ab).
#include <stdexcept>

#include "doctest/doctest.h"
#include "sim/gains.hpp"
#include "sim/json.hpp"

using frostbyte::sim::apply_gains;
using frostbyte::sim::parse_json;
using frostbyte::sim::RouteControl;

namespace {

RouteControl base() {
    RouteControl c;
    c.lateral = {1.0, 0.0, 0.1, 0.0, 2.0, 12.0};
    c.angular = {0.2, 0.5, 0.01, 10.0, 2.0, 12.0};
    c.motion.turn_tol_deg = 2.0;
    c.motion.move_tol_in = 1.0;
    c.motion.settle_s = 0.1;
    return c;
}

}  // namespace

TEST_CASE("Gains: leeres Objekt ändert nichts") {
    RouteControl s = base(), r = base();
    apply_gains(parse_json("{}"), s, r);
    CHECK(s.lateral.kp == doctest::Approx(1.0));
    CHECK(r.angular.ki == doctest::Approx(0.5));
    CHECK(s.motion.move_tol_in == doctest::Approx(1.0));
}

TEST_CASE("Gains: nur die genannten Felder des genannten Roboters werden ersetzt") {
    RouteControl s = base(), r = base();
    apply_gains(parse_json(R"({"_hinweis": "Kommentar",
        "robot_a": {"angular": {"kp": 0.3, "kd": 0.02}, "motion": {"turn_tol_deg": 0.5, "min_move_v": 1.1}},
        "robot_b": {"lateral": {"ki": 0.05, "i_zone": 3}}})"),
                s, r);
    CHECK(s.angular.kp == doctest::Approx(0.3));
    CHECK(s.angular.kd == doctest::Approx(0.02));
    CHECK(s.angular.ki == doctest::Approx(0.5));  // unverändert
    CHECK(s.motion.turn_tol_deg == doctest::Approx(0.5));
    CHECK(s.motion.min_move_v == doctest::Approx(1.1));
    CHECK(s.motion.move_tol_in == doctest::Approx(1.0));  // unverändert
    CHECK(s.lateral.kp == doctest::Approx(1.0));
    CHECK(r.lateral.ki == doctest::Approx(0.05));
    CHECK(r.lateral.i_zone == doctest::Approx(3.0));
    CHECK(r.angular.kp == doctest::Approx(0.2));
}

TEST_CASE("Gains: alle Felder von PidGains und MotionConfig sind erreichbar") {
    RouteControl s = base(), r = base();
    apply_gains(parse_json(R"({"robot_b": {
        "lateral": {"kp": 1, "ki": 2, "kd": 3, "i_zone": 4, "i_max_v": 5, "out_max_v": 6},
        "motion": {"max_volts": 11, "track_width_in": 12.5, "turn_tol_deg": 1, "move_tol_in": 0.3, "settle_s": 0.2,
                   "near_in": 3, "near_turn_deg": 15, "min_move_v": 0.7, "lookahead_in": 8, "follow_max_volts": 7,
                   "blocked_window_s": 0.6, "blocked_min_effort_v": 2.5, "blocked_min_motion_in": 0.4,
                   "blocked_min_motion_deg": 1.5}}})"),
                s, r);
    CHECK(r.lateral.out_max_v == doctest::Approx(6.0));
    CHECK(r.lateral.i_max_v == doctest::Approx(5.0));
    CHECK(r.motion.max_volts == doctest::Approx(11.0));
    CHECK(r.motion.track_width_in == doctest::Approx(12.5));
    CHECK(r.motion.near_turn_deg == doctest::Approx(15.0));
    CHECK(r.motion.blocked_min_motion_deg == doctest::Approx(1.5));
    CHECK(r.motion.lookahead_in == doctest::Approx(8.0));
}

TEST_CASE("Gains: Tippfehler und ungültige Werte werden gemeldet, nichts wird still ignoriert") {
    RouteControl s = base(), r = base();
    CHECK_THROWS_AS(apply_gains(parse_json(R"({"stacekr": {}})"), s, r), std::runtime_error);
    CHECK_THROWS_AS(apply_gains(parse_json(R"({"robot_a": {"angluar": {}}})"), s, r), std::runtime_error);
    CHECK_THROWS_AS(apply_gains(parse_json(R"({"robot_a": {"angular": {"kP": 1}}})"), s, r), std::runtime_error);
    CHECK_THROWS_AS(apply_gains(parse_json(R"({"robot_a": {"angular": {"kp": "1"}}})"), s, r), std::runtime_error);
    CHECK_THROWS_AS(apply_gains(parse_json(R"({"robot_a": {"angular": {"kp": -0.1}}})"), s, r), std::runtime_error);
    CHECK_THROWS_AS(apply_gains(parse_json(R"({"robot_a": {"motion": {"settle_s": null}}})"), s, r),
                    std::runtime_error);
    CHECK_THROWS_AS(apply_gains(parse_json(R"([1])"), s, r), std::runtime_error);
    // Fehlermeldung nennt den Pfad
    try {
        apply_gains(parse_json(R"({"robot_b": {"lateral": {"kq": 1}}})"), s, r);
        FAIL("erwartet: Fehler");
    } catch (const std::runtime_error& e) {
        CHECK(std::string(e.what()).find("robot_b.lateral.kq") != std::string::npos);
    }
}

TEST_CASE("Gains: ein Fehler lässt beide Roboter unverändert") {
    RouteControl s = base(), r = base();
    CHECK_THROWS(apply_gains(parse_json(R"({"robot_a": {"angular": {"kp": 9}}, "robot_b": {"x": {}}})"), s, r));
    CHECK(s.angular.kp == doctest::Approx(0.2));
}

TEST_CASE("Gains D-15: Profilmodus und seine Felder sind erreichbar, mode nur pid/profile") {
    RouteControl s = base(), r = base();
    apply_gains(parse_json(R"({"robot_a": {"motion": {"mode": "profile", "ff_ks_v": 0.5, "ff_kv_v_per_in_s": 0.2,
        "ff_ka_v_per_in_s2": 0.03, "profile_v_max_in_s": 30, "profile_a_max_in_s2": 50,
        "profile_turn_v_max_deg_s": 150, "profile_turn_a_max_deg_s2": 300}}})"),
                s, r);
    CHECK(s.motion.mode == frostbyte::MotionMode::profile);
    CHECK(s.motion.ff_ks_v == doctest::Approx(0.5));
    CHECK(s.motion.ff_kv_v_per_in_s == doctest::Approx(0.2));
    CHECK(s.motion.ff_ka_v_per_in_s2 == doctest::Approx(0.03));
    CHECK(s.motion.profile_v_max_in_s == doctest::Approx(30.0));
    CHECK(s.motion.profile_a_max_in_s2 == doctest::Approx(50.0));
    CHECK(s.motion.profile_turn_v_max_deg_s == doctest::Approx(150.0));
    CHECK(s.motion.profile_turn_a_max_deg_s2 == doctest::Approx(300.0));
    CHECK(r.motion.mode == frostbyte::MotionMode::pid);
    apply_gains(parse_json(R"({"robot_a": {"motion": {"mode": "pid"}}})"), s, r);
    CHECK(s.motion.mode == frostbyte::MotionMode::pid);
    CHECK_THROWS_AS(apply_gains(parse_json(R"({"robot_a": {"motion": {"mode": "trapez"}}})"), s, r),
                    std::runtime_error);
    CHECK_THROWS_AS(apply_gains(parse_json(R"({"robot_a": {"motion": {"mode": 1}}})"), s, r), std::runtime_error);
    try {
        apply_gains(parse_json(R"({"robot_b": {"motion": {"mode": "s"}}})"), s, r);
        FAIL("erwartet: Fehler");
    } catch (const std::runtime_error& e) {
        CHECK(std::string(e.what()).find("robot_b.motion.mode") != std::string::npos);
    }
}
