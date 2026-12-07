#include <cmath>
#include <limits>
#include <string>

#include "core/units.hpp"
#include "doctest/doctest.h"
#include "estimation/parallel_pair.hpp"

// D-28: zwei Parallelräder -> ein virtuelles Parallelrad bei y_mid. Synthetische Werte, nicht aus config/.
using namespace frostbyte;

namespace {

constexpr double nan_v = std::numeric_limits<double>::quiet_NaN();
constexpr double track_in = 12.0;
constexpr double y1 = 5.0;   // links
constexpr double y2 = -3.0;  // rechts
constexpr double y_mid = 1.0;

ParallelPairParams params() {
    ParallelPairParams p;
    p.y1_in = y1;
    p.y2_in = y2;
    p.track_width_in = track_in;
    p.jump_deg = 3.0;
    p.jump_in = 1.0;
    p.still_wheel_in = 0.01;
    p.still_drive_in = 0.1;
    p.still_cycles = 10;
    return p;
}

// Wahre Bewegung: Summe Vorwärtsweg fwd (Drehmitte) und Drehung th (rad). Räder messen fwd - th*y.
struct Rig {
    ParallelPair pair{params()};
    double fwd = 0.0, th = 0.0;
    double e1 = 0.0, e2 = 0.0;  // Fehler je Rad (Summe)
    double left() const { return fwd - th * track_in / 2.0; }
    double right() const { return fwd + th * track_in / 2.0; }
    double p1() const { return fwd - th * y1 + e1; }
    double p2() const { return fwd - th * y2 + e2; }
    double virt() const { return fwd - th * y_mid; }  // was ein Rad bei y_mid messen würde
    double imu_deg() const { return wrap_deg(rad_to_deg(th)); }
    void start() { pair.reset(p1(), true, p2(), true, left(), right(), imu_deg()); }
    void step(double dfwd, double dth, bool v1 = true, bool v2 = true, bool imu_ok = true, double imu_err_deg = 0.0) {
        fwd += dfwd;
        th += dth;
        pair.update(v1 ? p1() : nan_v, v1, v2 ? p2() : nan_v, v2, left(), right(), wrap_deg(imu_deg() + imu_err_deg),
                    imu_ok);
    }
};

}  // namespace

TEST_CASE("ParallelPair: beide gut -> Summe = virtuelles Rad bei y_mid, auch bei Drehung und Bogen") {
    Rig r;
    r.start();
    for (int i = 0; i < 50; ++i)
        r.step(0.2, 0.0);
    for (int i = 0; i < 50; ++i)
        r.step(0.0, deg_to_rad(1.0));
    for (int i = 0; i < 50; ++i)
        r.step(0.3, deg_to_rad(0.5));
    CHECK(r.pair.valid());
    CHECK_FALSE(r.pair.single());
    CHECK(r.pair.total_in() == doctest::Approx(r.virt()));
    CHECK(r.pair.y_mid_in() == doctest::Approx(y_mid));
}

TEST_CASE("ParallelPair: ein Rad ungültig -> sofort weiter mit dem anderen, Summe springt nicht, Grund + Token") {
    for (int which = 1; which <= 2; ++which) {
        CAPTURE(which);
        Rig r;
        r.start();
        for (int i = 0; i < 10; ++i)
            r.step(0.2, deg_to_rad(0.3));
        r.step(0.2, deg_to_rad(0.3), which != 1, which != 2);
        CHECK(r.pair.single());
        CHECK(r.pair.reason() ==
              (which == 1 ? ParallelPairReason::parallel1_invalid : ParallelPairReason::parallel2_invalid));
        CHECK(r.pair.total_in() == doctest::Approx(r.virt()));  // der Ausfalltakt rechnet mit dem anderen Rad
        for (int i = 0; i < 30; ++i)
            r.step(0.25, deg_to_rad(-0.4), which != 1, which != 2);
        CHECK(r.pair.total_in() == doctest::Approx(r.virt()));
        CHECK(r.pair.valid());
    }
}

TEST_CASE("ParallelPair: Rad springt -> im selben Takt nur das andere") {
    Rig r;
    r.start();
    r.step(0.2, 0.0);
    r.e2 = 5.0;
    r.step(0.2, 0.0);
    CHECK(r.pair.reason() == ParallelPairReason::parallel2_jump);
    CHECK(r.pair.total_in() == doctest::Approx(r.virt()));
}

TEST_CASE(
    "ParallelPair: Rad friert ein -> Verdachtstakte nur mit dem anderen, Summe stimmt in jedem Takt, dann stall") {
    Rig r;
    r.start();
    for (int i = 0; i < 15; ++i) {
        r.e1 -= 0.2;  // Rad 1 steht, obwohl der Roboter 0,2 in je Takt fährt
        r.step(0.2, 0.0);
        CHECK(r.pair.total_in() == doctest::Approx(r.virt()));  // nie die halbe Strecke
    }
    CHECK(r.pair.reason() == ParallelPairReason::parallel1_stall);
    CHECK(r.pair.valid());
}

TEST_CASE("ParallelPair: einzelnes Rad bei IMU-Sprung rechnet mit der Encoder-Drehung (kein falscher Radsprung)") {
    Rig r;
    r.start();
    r.step(0.2, deg_to_rad(0.5), true, false);  // Rad 2 weg: allein mit Rad 1 (Hebel y1 - y_mid = 4 in)
    REQUIRE(r.pair.single());
    r.step(0.2, deg_to_rad(0.5), true, false, true, 30.0);  // IMU springt um 30°
    CHECK(r.pair.total_in() == doctest::Approx(r.virt()));
}

TEST_CASE("ParallelPair: beide weg -> ungültig (darunter fällt die Odometrie zurück)") {
    Rig r;
    r.start();
    r.step(0.2, 0.0, false, false);
    CHECK_FALSE(r.pair.valid());
    Rig later;
    later.start();
    later.step(0.2, 0.0, false, true);
    later.step(0.2, 0.0, false, false);
    CHECK_FALSE(later.pair.valid());
    CHECK(later.pair.reason() == ParallelPairReason::parallel1_invalid);
}

TEST_CASE("ParallelPair: Reset mit einem ungültigen Rad startet mit dem anderen; reset hebt alles auf") {
    ParallelPair p(params());
    p.reset(3.0, true, nan_v, false, 0.0, 0.0, 0.0);
    CHECK(p.valid());
    CHECK(p.reason() == ParallelPairReason::parallel2_invalid);
    p.reset(nan_v, false, nan_v, false, 0.0, 0.0, 0.0);
    CHECK_FALSE(p.valid());
    p.reset(1.0, true, 2.0, true, 0.0, 0.0, 0.0);
    CHECK(p.valid());
    CHECK_FALSE(p.single());
    CHECK(p.total_in() == 0.0);
}

TEST_CASE("parallel_pair_token: Präfix ODO:SINGLE:, je Grund eigenes Token, nicht ODO:FALLBACK") {
    CHECK(parallel_pair_token(ParallelPairReason::none) == nullptr);
    const ParallelPairReason all[] = {ParallelPairReason::parallel1_invalid, ParallelPairReason::parallel1_jump,
                                      ParallelPairReason::parallel1_stall,   ParallelPairReason::parallel2_invalid,
                                      ParallelPairReason::parallel2_jump,    ParallelPairReason::parallel2_stall};
    for (ParallelPairReason a : all) {
        const std::string t = parallel_pair_token(a);
        CHECK(t.rfind("ODO:SINGLE:PARALLEL", 0) == 0);
        CHECK(t.find("FALLBACK") == std::string::npos);
        for (ParallelPairReason b : all)
            if (a != b)
                CHECK(t != std::string(parallel_pair_token(b)));
    }
    CHECK(std::string(parallel_pair_token(ParallelPairReason::parallel2_stall)) == "ODO:SINGLE:PARALLEL2_STALL");
}
