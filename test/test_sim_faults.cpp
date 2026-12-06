// SIM-50: Fehlerquellen im Fahrmodell (Totzeit, Auflösung Encoder/IMU, Asymmetrie links/rechts), schaltbar über
// roboter.<name>.fehlerquellen. Werte sind Testwerte, nicht aus sim/sim_params.json.
#include <cmath>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

#include "doctest/doctest.h"
#include "sim/drive.hpp"
#include "sim/faults.hpp"
#include "sim/json.hpp"
#include "sim/sensor_models.hpp"
#include "sim/world.hpp"

using namespace frostbyte::sim;

namespace {

const std::string fixtures = FB_TEST_FIXTURES;

Json params_with(const std::string& block) { return parse_json(R"({"roboter": {"stacker": {)" + block + R"(}}})"); }

SimConfig min_config() {
    return load_config(fixtures + "/sim_params_min.json", fixtures + "/field_min.json", fixtures + "/empty.route",
                       fixtures + "/empty.route", "none");
}

// Abstand der wahren Position (tx_in, ty_in) zur Zeit t_s von der zur Zeit 0.
double moved_at(const std::string& csv, double t_s) {
    std::istringstream in(csv);
    std::string line;
    std::getline(in, line);
    std::getline(in, line);
    double x0 = 0.0, y0 = 0.0;
    bool first = true;
    while (std::getline(in, line)) {
        std::vector<std::string> c;
        std::stringstream ss(line);
        std::string cell;
        while (std::getline(ss, cell, ','))
            c.push_back(cell);
        const double x = std::stod(c[9]), y = std::stod(c[10]);
        if (first) {
            x0 = x;
            y0 = y;
            first = false;
        }
        if (std::abs(std::stod(c[0]) - t_s) < 1e-9)
            return std::hypot(x - x0, y - y0);
    }
    FAIL("Zeile nicht gefunden");
    return 0.0;
}

}  // namespace

TEST_CASE("Fehlerquellen: fehlender Block oder aktiv=false heißt alles aus") {
    FaultParams f = load_fault_params(params_with(R"("antrieb": {})"), "stacker", 1);
    CHECK(f.totzeit_ms == 0);
    CHECK(f.asymmetrie == 0.0);
    CHECK(f.encoder_aufloesung_in == 0.0);
    CHECK(f.imu_aufloesung_deg == 0.0);
    f = load_fault_params(params_with(R"("fehlerquellen": {"aktiv": false, "totzeit_ms": 30, "asymmetrie": 0.02,
        "encoder_aufloesung_in": 0.01, "imu_aufloesung_deg": 0.1, "quelle": "test"})"),
                          "stacker", 1);
    CHECK(f.totzeit_ms == 0);
    CHECK(f.asymmetrie == 0.0);
}

TEST_CASE("Fehlerquellen: aktiv=true liest alle Werte, Fehler werden gemeldet") {
    const FaultParams f = load_fault_params(params_with(R"("fehlerquellen": {"aktiv": true, "totzeit_ms": 30,
        "asymmetrie": 0.02, "encoder_aufloesung_in": 0.01, "imu_aufloesung_deg": 0.1, "quelle": "test"})"),
                                            "stacker", 1);
    CHECK(f.totzeit_ms == 30);
    CHECK(f.asymmetrie == doctest::Approx(0.02));
    CHECK(f.encoder_aufloesung_in == doctest::Approx(0.01));
    CHECK(f.imu_aufloesung_deg == doctest::Approx(0.1));
    CHECK_THROWS_AS(load_fault_params(params_with(R"("fehlerquellen": {"aktiv": true, "totzeit_ms": -1,
        "asymmetrie": 0, "encoder_aufloesung_in": 0, "imu_aufloesung_deg": 0})"),
                                      "stacker", 1),
                    std::runtime_error);
    CHECK_THROWS_AS(load_fault_params(params_with(R"("fehlerquellen": {"aktiv": true, "totzeit_ms": 15,
        "asymmetrie": 0, "encoder_aufloesung_in": 0, "imu_aufloesung_deg": 0})"),
                                      "stacker", 10),
                    std::runtime_error);  // kein Vielfaches von schritt_ms
    CHECK_THROWS_AS(load_fault_params(params_with(R"("fehlerquellen": {"aktiv": true, "totzeit_ms": 0,
        "asymmetrie": 0.6, "encoder_aufloesung_in": 0, "imu_aufloesung_deg": 0})"),
                                      "stacker", 1),
                    std::runtime_error);  // Asymmetrie >= 0,5 ergibt keinen sinnvollen Antrieb
    CHECK_THROWS_AS(load_fault_params(params_with(R"("fehlerquellen": {"aktiv": true})"), "stacker", 1),
                    std::runtime_error);  // aktiv braucht alle Werte
}

TEST_CASE("Auflösung Encoder: auf die Summe gerundet, kleine Schritte gehen nicht verloren") {
    OdometryParams p;
    p.resolution_in = 1.0;
    OdometryModel odo(p, 0.0, 1);
    odo.step(0.3);
    CHECK(odo.measured_in() == 0.0);
    double sum = 0.0;
    for (int i = 0; i < 100; ++i) {
        odo.step(0.25);
        sum += 0.25;
    }
    CHECK(odo.measured_in() == doctest::Approx(25.0));  // 0,3 + 25 = 25,3 → 25 (kein Driften durch Runden je Schritt)
    odo.step(-0.6);
    CHECK(odo.measured_in() == doctest::Approx(25.0));  // 24,7 → 25
    odo.step(-0.3);
    CHECK(odo.measured_in() == doctest::Approx(24.0));  // 24,4 → 24
}

TEST_CASE("Auflösung Encoder: 0 = stufenlos wie bisher") {
    OdometryParams p;
    OdometryModel odo(p, 0.0, 1);
    odo.step(0.3);
    CHECK(odo.measured_in() == doctest::Approx(0.3));
}

TEST_CASE("Auflösung IMU: Messwert in Stufen, Grenze ±180 bleibt gewahrt") {
    ImuParams p;
    p.resolution_deg = 0.5;
    ImuModel imu(p, 0.0, 1);
    CHECK(imu.measure_deg(10.3, 0.0) == doctest::Approx(10.5));
    CHECK(imu.measure_deg(10.2, 0.0) == doctest::Approx(10.0));
    CHECK(imu.measure_deg(179.9, 0.0) == doctest::Approx(180.0));
    CHECK(imu.measure_deg(-179.9, 0.0) == doctest::Approx(180.0));
    ImuParams q;
    ImuModel exact(q, 0.0, 1);
    CHECK(exact.measure_deg(10.3, 0.0) == doctest::Approx(10.3));
}

TEST_CASE("Asymmetrie: je Seed fest, innerhalb der Grenze, 0 = keine") {
    CHECK(draw_asymmetry(0.0, 5) == 0.0);
    const double a = draw_asymmetry(0.03, 5);
    CHECK(a == draw_asymmetry(0.03, 5));
    bool differs = false;
    for (std::uint64_t s = 1; s < 50; ++s) {
        const double v = draw_asymmetry(0.03, s);
        CHECK(std::abs(v) <= 0.03);
        differs = differs || v != a;
    }
    CHECK(differs);
}

TEST_CASE("Asymmetrie im Fahrmodell: gleiche Spannung, ungleiche Seiten → Bogen statt Gerade") {
    DriveParams p{1.0, 0.2, 0.04, 12.0, 1.0, 12.0, 12.6, 386.1};
    DriveModel even(p, Pose{0, 0, 0});
    DriveModel skew(p, Pose{0, 0, 0});
    skew.set_side_gain(1.05, 0.95);
    for (int i = 0; i < 1000; ++i) {
        even.step(0.001, 6.0, 6.0);
        skew.step(0.001, 6.0, 6.0);
    }
    CHECK(even.pose().h_deg == doctest::Approx(0.0));
    CHECK(skew.pose().h_deg < -1.0);  // links stärker → dreht nach rechts (im Uhrzeigersinn)
}

TEST_CASE("Totzeit: der Roboter fährt erst nach der Totzeit los") {
    SimConfig cfg = min_config();
    cfg.stacker.open_loop = [](int) { return std::make_pair(8.0, 8.0); };
    std::ostringstream s0, r0;
    run_match(cfg, 1, s0, r0);
    cfg.stacker.faults.totzeit_ms = 40;
    std::ostringstream s1, r1;
    run_match(cfg, 1, s1, r1);
    CHECK(moved_at(s0.str(), 0.04) > 0.001);  // ohne Totzeit schon unterwegs
    CHECK(moved_at(s1.str(), 0.04) == 0.0);   // mit 40 ms noch am Start
    CHECK(moved_at(s1.str(), 0.08) > 0.001);
}

TEST_CASE("Totzeit: bei Matchende 0:00 wirkt trotzdem 0 V (kein Nachlaufen aus der Warteschlange)") {
    SimConfig cfg = min_config();
    // Bis 59,99 s volle Spannung, ab 60,00 s 0 V: mit Totzeit stünde sonst noch 59,96 s-Spannung an.
    cfg.stacker.open_loop = [](int t_ms) { return t_ms < 60000 ? std::make_pair(8.0, 8.0) : std::make_pair(0.0, 0.0); };
    cfg.stacker.faults.totzeit_ms = 40;
    std::ostringstream s, r;
    const RunResult res = run_match(cfg, 1, s, r);
    CHECK(res.rule_violations == 0);
    CHECK(res.effective_volts_at_end == 0.0);
}
