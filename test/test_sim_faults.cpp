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
        "asymmetrie": 0.02, "encoder_aufloesung_in": 0.01, "imu_aufloesung_deg": 0.1, "akku_einbruch_V_pro_V": 0.04,
        "dreh_reibung_V": 0.5, "quelle": "test"})"),
                                            "stacker", 1);
    CHECK(f.totzeit_ms == 30);
    CHECK(f.akku_einbruch_V_pro_V == doctest::Approx(0.04));
    CHECK(f.dreh_reibung_V == doctest::Approx(0.5));
    CHECK(f.asymmetrie == doctest::Approx(0.02));
    CHECK(f.encoder_aufloesung_in == doctest::Approx(0.01));
    CHECK(f.imu_aufloesung_deg == doctest::Approx(0.1));
    CHECK_THROWS_AS(load_fault_params(params_with(R"("fehlerquellen": {"aktiv": true, "totzeit_ms": -1,
        "asymmetrie": 0, "encoder_aufloesung_in": 0, "imu_aufloesung_deg": 0,
        "akku_einbruch_V_pro_V": 0, "dreh_reibung_V": 0})"),
                                      "stacker", 1),
                    std::runtime_error);
    CHECK_THROWS_AS(load_fault_params(params_with(R"("fehlerquellen": {"aktiv": true, "totzeit_ms": 15,
        "asymmetrie": 0, "encoder_aufloesung_in": 0, "imu_aufloesung_deg": 0,
        "akku_einbruch_V_pro_V": 0, "dreh_reibung_V": 0})"),
                                      "stacker", 10),
                    std::runtime_error);  // kein Vielfaches von schritt_ms
    CHECK_THROWS_AS(load_fault_params(params_with(R"("fehlerquellen": {"aktiv": true, "totzeit_ms": 0,
        "asymmetrie": 0.6, "encoder_aufloesung_in": 0, "imu_aufloesung_deg": 0,
        "akku_einbruch_V_pro_V": 0, "dreh_reibung_V": 0})"),
                                      "stacker", 1),
                    std::runtime_error);  // Asymmetrie >= 0,5 ergibt keinen sinnvollen Antrieb
    CHECK_THROWS_AS(load_fault_params(params_with(R"("fehlerquellen": {"aktiv": true})"), "stacker", 1),
                    std::runtime_error);  // aktiv braucht alle Werte
    // SIM-53: die neuen Felder sind bei aktiv Pflicht und nicht negativ
    CHECK_THROWS_AS(load_fault_params(params_with(R"("fehlerquellen": {"aktiv": true, "totzeit_ms": 0,
        "asymmetrie": 0, "encoder_aufloesung_in": 0, "imu_aufloesung_deg": 0, "dreh_reibung_V": 0})"),
                                      "stacker", 1),
                    std::runtime_error);  // akku_einbruch_V_pro_V fehlt
    CHECK_THROWS_AS(load_fault_params(params_with(R"("fehlerquellen": {"aktiv": true, "totzeit_ms": 0,
        "asymmetrie": 0, "encoder_aufloesung_in": 0, "imu_aufloesung_deg": 0, "akku_einbruch_V_pro_V": 0})"),
                                      "stacker", 1),
                    std::runtime_error);  // dreh_reibung_V fehlt
    CHECK_THROWS_AS(load_fault_params(params_with(R"("fehlerquellen": {"aktiv": true, "totzeit_ms": 0,
        "asymmetrie": 0, "encoder_aufloesung_in": 0, "imu_aufloesung_deg": 0, "akku_einbruch_V_pro_V": -0.1,
        "dreh_reibung_V": 0})"),
                                      "stacker", 1),
                    std::runtime_error);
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

// ---- SIM-53: Akku-Einbruch (ein Akku für beide Seiten) und Drehreibung ----

TEST_CASE("Akku-Einbruch: erster Schritt aus dem Stand, beide Seiten 12 V, von Hand nachgerechnet") {
    // akku 12,0 V, motor_max 12 V: ohne Einbruch wirken 12 V. Mit 0,05 V je V Momentanspannung (Summe beider Seiten):
    // Momentanspannung je Seite = |12 − kV·0| = 12 → Einbruch 0,05·24 = 1,2 V → wirksam 10,8 V.
    DriveParams p{1.0, 0.2, 0.04, 12.0, 100.0, 12.0, 12.0, 386.1};  // mu groß: kein Schlupf
    DriveModel plain(p, Pose{0, 0, 0});
    DriveModel sag(p, Pose{0, 0, 0});
    sag.set_battery_sag(0.05);
    plain.step(0.001, 12.0, 12.0);
    sag.step(0.001, 12.0, 12.0);
    CHECK(plain.links_in_s() == doctest::Approx((12.0 - 1.0) / 0.04 * 0.001));
    CHECK(sag.links_in_s() == doctest::Approx((10.8 - 1.0) / 0.04 * 0.001));
    CHECK(sag.rechts_in_s() == doctest::Approx(sag.links_in_s()));
}

TEST_CASE("Akku-Einbruch: ein gemeinsamer Akku – beide Seiten voll beschleunigen je Seite schwächer als eine") {
    DriveParams p{1.0, 0.2, 0.04, 12.0, 100.0, 12.0, 12.0, 386.1};
    DriveModel both(p, Pose{0, 0, 0});
    DriveModel one(p, Pose{0, 0, 0});
    both.set_battery_sag(0.05);
    one.set_battery_sag(0.05);
    both.step(0.001, 12.0, 12.0);
    one.step(0.001, 12.0, 0.0);
    CHECK(one.links_in_s() > both.links_in_s() + 1e-6);
    CHECK(one.links_in_s() == doctest::Approx((12.0 - 0.05 * 12.0 - 1.0) / 0.04 * 0.001));
}

TEST_CASE("Akku-Einbruch: nie über den Nennwert (Bremsen/Gegenlenken), 0 = wie bisher") {
    DriveParams p{1.0, 0.2, 0.04, 12.0, 100.0, 12.6, 11.0, 386.1};  // Akku 11 V unter motor_max: Grenze ist der Akku
    DriveModel a(p, Pose{0, 0, 0});
    DriveModel b(p, Pose{0, 0, 0});
    b.set_battery_sag(0.05);
    for (int i = 0; i < 500; ++i) {  // auf Tempo bringen, dann voll gegen die Fahrtrichtung
        a.step(0.001, 12.0, 12.0);
        b.step(0.001, 12.0, 12.0);
    }
    CHECK(b.links_in_s() < a.links_in_s());  // mit Einbruch langsamer
    // Gegenspannung: Strom sehr hoch, die Grenze darf trotzdem nur sinken, nie über 11 V steigen
    DriveModel c(p, Pose{0, 0, 0});
    c.set_battery_sag(0.05);
    for (int i = 0; i < 500; ++i)
        c.step(0.001, 12.0, 12.0);
    const double v0 = c.links_in_s();
    c.step(0.001, -12.0, -12.0);
    const double decel_with = (v0 - c.links_in_s()) / 0.001;
    const double decel_max = (11.0 + 1.0 + 0.2 * v0) / 0.04;  // Kennlinie mit vollen 11 V
    CHECK(decel_with <= decel_max + 1e-6);
    // 0 = byte-gleich wie ohne Setter
    DriveModel d(p, Pose{0, 0, 0});
    DriveModel e(p, Pose{0, 0, 0});
    e.set_battery_sag(0.0);
    for (int i = 0; i < 300; ++i) {
        d.step(0.001, 9.0, -4.0);
        e.step(0.001, 9.0, -4.0);
    }
    CHECK(d.pose().x_in == e.pose().x_in);
    CHECK(d.pose().h_deg == e.pose().h_deg);
}

TEST_CASE("Drehreibung: Punktdrehung erreicht nur (V − kS − f)/kV, geradeaus unverändert") {
    DriveParams p{1.0, 0.2, 0.04, 12.0, 100.0, 12.0, 12.6, 386.1};
    DriveModel turn(p, Pose{0, 0, 0});
    turn.set_turn_friction(0.5);
    for (int i = 0; i < 5000; ++i)
        turn.step(0.001, -6.0, 6.0);
    CHECK(turn.rechts_in_s() == doctest::Approx((6.0 - 1.0 - 0.5) / 0.2).epsilon(1e-3));
    CHECK(turn.links_in_s() == doctest::Approx(-(6.0 - 1.0 - 0.5) / 0.2).epsilon(1e-3));

    DriveModel straight(p, Pose{0, 0, 0});
    DriveModel plain(p, Pose{0, 0, 0});
    straight.set_turn_friction(0.5);
    for (int i = 0; i < 2000; ++i) {
        straight.step(0.001, 6.0, 6.0);
        plain.step(0.001, 6.0, 6.0);
    }
    CHECK(straight.pose().x_in == plain.pose().x_in);
    CHECK(straight.pose().y_in == plain.pose().y_in);
    CHECK(straight.links_in_s() == plain.links_in_s());
}

TEST_CASE("Drehreibung: im Stand hält sie wie Haftreibung; Bogen liegt zwischen gerade und Punktdrehung") {
    DriveParams p{1.0, 0.2, 0.04, 12.0, 100.0, 12.0, 12.6, 386.1};
    DriveModel still(p, Pose{0, 0, 0});
    still.set_turn_friction(0.5);
    for (int i = 0; i < 100; ++i)
        still.step(0.001, -1.3, 1.3);  // kS < 1,3 < kS + f
    CHECK(still.links_in_s() == 0.0);
    CHECK(still.rechts_in_s() == 0.0);
    CHECK(std::isfinite(still.pose().h_deg));
    // Bogen: links 3 V, rechts 6 V. Drehrate mit Drehreibung kleiner als ohne, aber größer als null; die
    // Vorwärtsgeschwindigkeit (Mittel der Seiten) bleibt, Schrubben bremst nur die Drehung.
    DriveModel arc(p, Pose{0, 0, 0});
    DriveModel arc0(p, Pose{0, 0, 0});
    arc.set_turn_friction(0.5);
    for (int i = 0; i < 3000; ++i) {
        arc.step(0.001, 3.0, 6.0);
        arc0.step(0.001, 3.0, 6.0);
    }
    CHECK(arc.heading_rate_deg_s() > 0.0);
    CHECK(arc.heading_rate_deg_s() < arc0.heading_rate_deg_s());
    CHECK(arc.links_in_s() + arc.rechts_in_s() == doctest::Approx(arc0.links_in_s() + arc0.rechts_in_s()));
    // 0/0: alles steht, keine Spannung → kein NaN
    DriveModel zero(p, Pose{0, 0, 0});
    zero.set_turn_friction(0.5);
    zero.step(0.001, 0.0, 0.0);
    CHECK(std::isfinite(zero.pose().x_in));
}

TEST_CASE("Drehreibung: Bremsmodus brake bleibt wie 0 V (D-16), auch beim Drehen") {
    DriveParams p{1.0, 0.2, 0.04, 12.0, 100.0, 12.0, 12.6, 386.1};
    DriveModel a(p, Pose{0, 0, 0});
    a.set_turn_friction(0.5);
    for (int i = 0; i < 1000; ++i)
        a.step(0.001, -6.0, 6.0);
    DriveModel b = a;
    a.step(0.001, 0.0, 0.0);
    b.step(0.001, 0.0, 0.0, frostbyte::DriveBrake::brake);
    CHECK(b.links_in_s() == doctest::Approx(a.links_in_s()));
    CHECK(b.rechts_in_s() == doctest::Approx(a.rechts_in_s()));
    // coast bremst die Drehung mit Schrubben stärker als ohne
    p.coast_kv_anteil = 0.1;
    DriveModel c(p, Pose{0, 0, 0});
    DriveModel c0(p, Pose{0, 0, 0});
    c.set_turn_friction(0.5);
    for (int i = 0; i < 1000; ++i) {
        c.step(0.001, -6.0, 6.0);
        c0.step(0.001, -6.0, 6.0);
    }
    const double vc = c.rechts_in_s(), vc0 = c0.rechts_in_s();
    c.step(0.001, 0.0, 0.0, frostbyte::DriveBrake::coast);
    c0.step(0.001, 0.0, 0.0, frostbyte::DriveBrake::coast);
    CHECK(vc - c.rechts_in_s() > vc0 - c0.rechts_in_s());
}

TEST_CASE("Drehreibung: treibt ein stehendes Rad nie allein an (Schwenkdrehung, f > kS)") {
    DriveParams p{1.0, 0.2, 0.04, 12.0, 100.0, 12.0, 12.6, 386.1};
    DriveModel m(p, Pose{0, 0, 0});
    m.set_turn_friction(1.2);  // f = 1,2·kS
    for (int i = 0; i < 1000; ++i)
        m.step(0.001, 0.0, 6.0);
    CHECK(m.links_in_s() == 0.0);
    CHECK(m.rechts_in_s() > 0.0);
}

TEST_CASE("Welt: fehlerquellen akku_einbruch und dreh_reibung kommen im Fahrmodell an") {
    // Drehung am Ort: mit Drehreibung nach 1 s weniger gedreht.
    auto heading_at = [](const std::string& csv, double t_s) {
        std::istringstream in(csv);
        std::string line;
        std::getline(in, line);
        std::getline(in, line);
        while (std::getline(in, line)) {
            std::vector<std::string> c;
            std::stringstream ss(line);
            std::string cell;
            while (std::getline(ss, cell, ','))
                c.push_back(cell);
            if (std::abs(std::stod(c[0]) - t_s) < 1e-9)
                return std::stod(c[11]);
        }
        FAIL("Zeile nicht gefunden");
        return 0.0;
    };
    SimConfig cfg = min_config();
    cfg.stacker.open_loop = [](int) { return std::make_pair(-4.0, 4.0); };
    std::ostringstream s0, r0, s1, r1;
    run_match(cfg, 1, s0, r0);
    cfg.stacker.faults.dreh_reibung_V = 0.5;
    run_match(cfg, 1, s1, r1);
    CHECK(std::abs(heading_at(s1.str(), 0.3)) < std::abs(heading_at(s0.str(), 0.3)) - 1.0);

    // Vollgas-Start mit Akku unter motor_max: mit Einbruch nach 0,2 s weniger weit.
    SimConfig g = min_config();
    g.stacker.drive.akku_V = 11.5;
    g.stacker.open_loop = [](int) { return std::make_pair(12.0, 12.0); };
    std::ostringstream a0, b0, a1, b1;
    run_match(g, 1, a0, b0);
    g.stacker.faults.akku_einbruch_V_pro_V = 0.05;
    run_match(g, 1, a1, b1);
    CHECK(moved_at(a1.str(), 0.2) < moved_at(a0.str(), 0.2) - 0.01);
}
