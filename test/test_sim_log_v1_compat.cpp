#include <cstdint>
#include <iostream>
#include <limits>
#include <sstream>
#include <string>
#include <vector>

#include "doctest/doctest.h"
#include "sim/distance_model.hpp"
#include "sim/localization_sim.hpp"
#include "sim/route_parser.hpp"
#include "sim/world.hpp"

// D-27: Log v2 hängt nur Spalten an. Die Zellen von Log v1 müssen im selben Lauf unverändert bleiben, auch mit
// Rauschen und Aussetzern der Distanzsensoren (ein zusätzlicher Zufallszug im Modell würde wall_reset verschieben).
// Vergleich im selben Build mit und ohne Log-Messung; Testwerte, nicht die Schätzungen aus sim_params.json.
using namespace frostbyte::sim;
using frostbyte::DistanceMount;

namespace {

const std::string fixtures = FB_TEST_FIXTURES;
constexpr double nan_v = std::numeric_limits<double>::quiet_NaN();

SimConfig noisy_wall_config() {
    SimConfig cfg = load_config(fixtures + "/sim_params_min.json", fixtures + "/field_min.json",
                                fixtures + "/empty.route", fixtures + "/empty.route", "realistic");
    LocalizationSimParams lp;
    lp.enabled = true;
    lp.mount = frostbyte::TrackingGeometry{.parallel_y_in = 2.5, .perpendicular_x_in = -3.0};
    cfg.robot_a.sensors.localization = lp;
    DistanceSimParams p;
    p.enabled = true;
    p.max_range_in = 60.0;
    p.sigma_in = 0.3;
    p.dropout_fraction = 0.05;
    p.mount[0] = DistanceMount{nan_v, nan_v, nan_v};
    p.mount[1] = DistanceMount{nan_v, nan_v, nan_v};
    p.mount[2] = DistanceMount{0.0, 5.0, 90.0};
    p.mount[3] = DistanceMount{0.0, -5.0, -90.0};
    cfg.robot_a.sensors.distance = p;
    cfg.robot_a.start = Pose{0.0, -40.0, 0.0};
    RouteNames names;
    const RouteResult r = parse_route(
        "start pose x=0 y=-40 h=0\nwall_reset right timeout=1\nwall_reset left timeout=1\nend hold\n", names);
    REQUIRE(r.ok());
    cfg.robot_a.cmds = r.cmds;
    cfg.robot_b.cmds.clear();
    cfg.robot_b.start.reset();
    return cfg;
}

}  // namespace

namespace {

// Zeilen ohne die vier letzten Zellen (v1-Teil); Kopfzeile und Spaltenzeile übersprungen.
std::vector<std::string> v1_part(const std::string& log) {
    std::vector<std::string> out;
    std::istringstream in(log);
    std::string line;
    std::getline(in, line);
    std::getline(in, line);
    while (std::getline(in, line)) {
        std::size_t cut = line.size();
        for (int k = 0; k < 4; ++k)
            cut = line.rfind(',', cut - 1);
        out.push_back(line.substr(0, cut));
    }
    return out;
}

}  // namespace

TEST_CASE("D-27: Log-Messungen der Distanzsensoren ändern keine v1-Zelle (Rauschen, Aussetzer, wall_reset)") {
    SimConfig with = noisy_wall_config();
    SimConfig without = noisy_wall_config();
    without.log_distance = false;
    std::ostringstream s1, r1, s2, r2;
    run_match(with, 7, s1, r1);
    run_match(without, 7, s2, r2);
    const auto a = v1_part(s1.str());
    const auto b = v1_part(s2.str());
    REQUIRE(a.size() == 3001);
    REQUIRE(b.size() == a.size());
    int differing = 0;
    for (std::size_t i = 0; i < a.size(); ++i)
        differing += a[i] != b[i];
    CHECK(differing == 0);
    CHECK(s1.str().find("WALL:ACCEPTED:Y:") != std::string::npos);  // wall_reset lief wirklich
    CHECK(s1.str() != s2.str());                                    // und die Log-Spalten sind gefüllt
    // Rechts sieht die Wand (32 in), fast jede Zeile gefüllt (Aussetzer 5 %); links liegt die Wand außer Reichweite
    // (112 in > 60 in), vorn und hinten sind nicht verbaut: leer.
    int right = 0, left = 0, front = 0, back = 0;
    std::istringstream in(s1.str());
    std::string line;
    std::getline(in, line);
    std::getline(in, line);
    while (std::getline(in, line)) {
        std::vector<std::string> c;
        std::size_t cut = line.size();
        for (int k = 0; k < 4; ++k) {
            const std::size_t comma = line.rfind(',', cut - 1);
            c.insert(c.begin(), line.substr(comma + 1, cut - comma - 1));
            cut = comma;
        }
        front += !c[0].empty();
        back += !c[1].empty();
        left += !c[2].empty();
        right += !c[3].empty();
    }
    CHECK(right > 2500);
    CHECK(left == 0);
    CHECK(front == 0);
    CHECK(back == 0);
    // Der Stand vor D-27 (Log v1, Commit 8dc8b7e) lieferte für diese Konfiguration und Seed 7 FNV-1a 14956374067730006801
    // über alle 3001 Datenzeilen; einmaliger Nachweis (ADR-059), kein Dauertest wegen libm je Betriebssystem.
}

TEST_CASE("D-27: ohne Distanzsensoren sind die vier Zellen leer") {
    SimConfig cfg = noisy_wall_config();
    cfg.robot_a.sensors.distance.enabled = false;
    cfg.robot_a.cmds.clear();
    std::ostringstream s, r;
    run_match(cfg, 7, s, r);
    // view_of schneidet die Zellen ab; eine Zeile ohne Sensoren endet auf vier Kommas
    std::istringstream in(s.str());
    std::string line;
    std::getline(in, line);
    std::getline(in, line);
    std::getline(in, line);
    REQUIRE(line.size() > 4);
    CHECK(line.substr(line.size() - 4) == ",,,,");
}
