#include <cstdint>
#include <iostream>
#include <limits>
#include <sstream>
#include <string>

#include "doctest/doctest.h"
#include "sim/distance_model.hpp"
#include "sim/localization_sim.hpp"
#include "sim/route_parser.hpp"
#include "sim/world.hpp"

// D-27: Log v2 hängt nur Spalten an. Die Zellen von Log v1 müssen im selben Lauf unverändert bleiben, auch mit
// Rauschen und Aussetzern der Distanzsensoren (ein zusätzlicher Zufallszug im Modell würde wall_reset verschieben).
// Referenz: Hash der v1-Zeilen aus dem Stand vor D-27 (Commit 8dc8b7e); Testwerte, nicht die Schätzungen aus sim_params.json.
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
    cfg.stacker.sensors.localization = lp;
    DistanceSimParams p;
    p.enabled = true;
    p.max_range_in = 60.0;
    p.sigma_in = 0.3;
    p.dropout_fraction = 0.05;
    p.mount[0] = DistanceMount{nan_v, nan_v, nan_v};
    p.mount[1] = DistanceMount{nan_v, nan_v, nan_v};
    p.mount[2] = DistanceMount{0.0, 5.0, 90.0};
    p.mount[3] = DistanceMount{0.0, -5.0, -90.0};
    cfg.stacker.sensors.distance = p;
    cfg.stacker.start = Pose{0.0, -40.0, 0.0};
    RouteNames names;
    const RouteResult r = parse_route(
        "start pose x=0 y=-40 h=0\nwall_reset right timeout=1\nwall_reset left timeout=1\nend hold\n", names);
    REQUIRE(r.ok());
    cfg.stacker.cmds = r.cmds;
    cfg.runner.cmds.clear();
    cfg.runner.start.reset();
    return cfg;
}

}  // namespace

namespace {

struct V1View {
    std::uint64_t hash = 1469598103934665603ull;  // FNV-1a über alle v1-Zellen der Datenzeilen
    int lines = 0;
    int right_filled = 0, left_filled = 0, front_filled = 0, back_filled = 0;
};

// Schneidet je Datenzeile die vier angehängten Spalten ab und hasht den Rest; zählt, wo die neuen Zellen gefüllt sind.
V1View view_of(const std::string& log) {
    V1View v;
    std::istringstream in(log);
    std::string line;
    std::getline(in, line);
    std::getline(in, line);
    while (std::getline(in, line)) {
        std::size_t cut = line.size();
        std::string cells[4];
        for (int k = 3; k >= 0; --k) {
            const std::size_t comma = line.rfind(',', cut - 1);
            cells[k] = line.substr(comma + 1, cut - comma - 1);
            cut = comma;
        }
        const std::string v1 = line.substr(0, cut);
        for (unsigned char c : v1) {
            v.hash ^= c;
            v.hash *= 1099511628211ull;
        }
        v.hash ^= '\n';
        v.hash *= 1099511628211ull;
        ++v.lines;
        v.front_filled += !cells[0].empty();
        v.back_filled += !cells[1].empty();
        v.left_filled += !cells[2].empty();
        v.right_filled += !cells[3].empty();
    }
    return v;
}

}  // namespace

TEST_CASE("D-27: Log v2 lässt alle v1-Zellen unverändert (Rauschen, Aussetzer, wall_reset), neue Spalten gefüllt") {
    SimConfig cfg = noisy_wall_config();
    cfg.build = "ref";
    std::ostringstream s, r;
    run_match(cfg, 7, s, r);
    const V1View v = view_of(s.str());
    // Referenz aus dem Stand vor D-27 (Log v1, Commit 8dc8b7e), gleiche Konfiguration und Seed.
    CHECK(v.lines == 3001);
    CHECK(v.hash == 14956374067730006801ull);
    CHECK(s.str().find("WALL:ACCEPTED:Y:") != std::string::npos);
    // Rechts sieht die Wand (32 in), fast jede Zeile gefüllt (Aussetzer 5 %); links liegt die Wand außer Reichweite
    // (112 in > 60 in), vorn und hinten sind nicht verbaut: leer.
    CHECK(v.right_filled > 2500);
    CHECK(v.left_filled == 0);
    CHECK(v.front_filled == 0);
    CHECK(v.back_filled == 0);
}

TEST_CASE("D-27: ohne Distanzsensoren sind die vier Zellen leer") {
    SimConfig cfg = noisy_wall_config();
    cfg.stacker.sensors.distance.enabled = false;
    cfg.stacker.cmds.clear();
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
