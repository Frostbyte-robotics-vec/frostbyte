#include <algorithm>
#include <cmath>
#include <sstream>
#include <string>
#include <vector>

#include "config/robot_a.hpp"
#include "config/robot_b.hpp"
#include "doctest/doctest.h"
#include "sim/world.hpp"

using namespace frostbyte::sim;

// SIM-44: GPS-Fusion im Steuertakt der Simulation. Die Fusionswerte stehen hier im Test (Fixture), nicht aus
// sim_params.json (dort Platzhalter).
namespace {

const std::string fixtures = FB_TEST_FIXTURES;

// Roboter A fährt 2 s mit 6 V geradeaus (+y), danach steht er; der Wegmesser hat 10 % Skalierungsfehler.
SimConfig drifting_config() {
    SimConfig cfg = load_config(fixtures + "/sim_params_min.json", fixtures + "/field_min.json",
                                fixtures + "/empty.route", fixtures + "/empty.route");
    cfg.robot_a.sensors.odometry.scale_error = 0.1;
    cfg.robot_a.closed_loop = [](int t_ms, const Pose&) {
        return t_ms < 2000 ? std::make_pair(6.0, 6.0) : std::make_pair(0.0, 0.0);
    };
    cfg.robot_a.sensors.fusion = {true, {3.0, 5.0, 20.0, 0.1, 0.0, 20}};
    return cfg;
}

std::vector<std::string> last_cells(const std::string& log) {
    const std::string last = log.substr(log.rfind('\n', log.size() - 2) + 1);
    std::vector<std::string> cells;
    std::istringstream row(last.substr(0, last.size() - 1));
    for (std::string c; std::getline(row, c, ',');)
        cells.push_back(c);
    return cells;
}

// Abstand Schätzpose (x_in, y_in) zur wahren Pose (tx_in, ty_in) in der letzten Logzeile.
double final_error_in(const std::string& log) {
    const auto c = last_cells(log);
    REQUIRE(c.size() >= 12);
    return std::hypot(std::stod(c[2]) - std::stod(c[9]), std::stod(c[3]) - std::stod(c[10]));
}

double run_error_in(SimConfig cfg, std::uint64_t seed) {
    std::ostringstream s, r;
    run_match(cfg, seed, s, r);
    return final_error_in(s.str());
}

}  // namespace

TEST_CASE("Fusion: ohne Fusion bleibt der Wegmesser-Fehler stehen (Gegenprobe)") {
    SimConfig cfg = drifting_config();
    cfg.robot_a.sensors.fusion.enabled = false;
    CHECK(run_error_in(cfg, 1) > 2.0);
}

TEST_CASE("Fusion: mit GPS wird die Schätzpose auf höchstens 1 in an die wahre Pose gezogen") {
    for (std::uint64_t seed = 1; seed <= 5; ++seed)
        CHECK(run_error_in(drifting_config(), seed) <= 1.0);
}

TEST_CASE("Fusion: ohne GPS (nur Aussetzer) bleibt es bei der Odometrie") {
    SimConfig cfg = drifting_config();
    cfg.robot_a.sensors.gps.dropout_fraction = 1.0;
    CHECK(run_error_in(cfg, 1) > 2.0);
}

TEST_CASE("Fusion: gleicher Seed = byte-gleiches Log") {
    std::ostringstream s1, r1, s2, r2;
    run_match(drifting_config(), 3, s1, r1);
    run_match(drifting_config(), 3, s2, r2);
    CHECK(s1.str() == s2.str());
    CHECK(r1.str() == r2.str());
}

namespace {
// Alle GPS-Token (D-20) aus der Spalte event, in Reihenfolge.
std::vector<std::string> gps_tokens(const std::string& log) {
    std::vector<std::string> out;
    std::istringstream lines(log);
    for (std::string line; std::getline(lines, line);) {
        if (line.empty() || line[0] == '#')
            continue;
        for (std::size_t p = line.find("GPS:"); p != std::string::npos; p = line.find("GPS:", p + 1)) {
            std::size_t e = p;
            while (e < line.size() && line[e] != ';' && line[e] != ',')
                ++e;
            out.push_back(line.substr(p, e - p));
        }
    }
    return out;
}
}  // namespace

TEST_CASE("Fusion: Sim-Log hat dieselben GPS-Token wie der Roboter, nur bei Wechsel (D-20)") {
    std::ostringstream s, r;
    run_match(drifting_config(), 1, s, r);
    const auto tokens = gps_tokens(s.str());
    REQUIRE(tokens.size() >= 2);
    // Stillstand am Anfang, dann Fahrt mit 6 V (schneller als max_speed 5 in/s), danach wieder Stillstand.
    CHECK(tokens.front() == "GPS:ACCEPTED");
    CHECK(std::find(tokens.begin(), tokens.end(), "GPS:TOO_FAST") != tokens.end());
    CHECK(tokens.back() == "GPS:ACCEPTED");
    for (std::size_t i = 1; i < tokens.size(); ++i)
        CHECK(tokens[i] != tokens[i - 1]);
    for (const std::string& t : tokens)
        CHECK((t == "GPS:ACCEPTED" || t == "GPS:OUTLIER" || t == "GPS:TOO_FAST" || t == "GPS:BAD_QUALITY"));
}

TEST_CASE("Fusion aus: keine GPS-Token im Sim-Log") {
    SimConfig cfg = drifting_config();
    cfg.robot_a.sensors.fusion.enabled = false;
    std::ostringstream s, r;
    run_match(cfg, 1, s, r);
    CHECK(gps_tokens(s.str()).empty());
}

TEST_CASE("load_config: Fusionswerte kommen aus config/, nicht aus sim_params.json (D-20)") {
    const SimConfig cfg = load_config(fixtures + "/sim_params_min.json", fixtures + "/field_min.json",
                                      fixtures + "/empty.route", fixtures + "/empty.route");
    const auto& s = cfg.robot_a.sensors.fusion.params;
    const auto& c = config::robot_a::localization.gps.fusion;
    CHECK(s.gate_in == c.gate_in);
    CHECK(s.max_error_in == c.max_error_in);
    CHECK(s.position_gain == c.position_gain);
    CHECK(s.resync_samples == c.resync_samples);
    CHECK(cfg.robot_b.sensors.fusion.params.gate_in == config::robot_b::localization.gps.fusion.gate_in);
}
