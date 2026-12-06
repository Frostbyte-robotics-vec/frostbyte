#include <cmath>
#include <initializer_list>
#include <limits>

#include "control/motion_profile.hpp"
#include "doctest/doctest.h"

using namespace frostbyte;

// Testwerte von Hand gewählt, unabhängig von config/ und sim_params.json.

TEST_CASE("MotionProfile: Trapez hält v_max und a_max ein und endet exakt am Ziel") {
    TrapezProfile p;
    REQUIRE(p.plan(48.0, 40.0, 80.0));
    // Beschleunigen 0,5 s (10 in), Fahren 0,7 s (28 in), Bremsen 0,5 s (10 in)
    CHECK(p.duration_s() == doctest::Approx(1.7));
    CHECK(p.peak_v() == doctest::Approx(40.0));
    double prev_pos = 0.0;
    for (int i = 0; i <= 2000; ++i) {
        const double t = 2.0 * i / 2000.0;
        const ProfileSample s = p.sample(t);
        CHECK(std::fabs(s.vel) <= 40.0 + 1e-9);
        CHECK(std::fabs(s.acc) <= 80.0 + 1e-9);
        CHECK(s.pos >= prev_pos - 1e-12);  // nie rückwärts
        CHECK(s.pos <= 48.0 + 1e-9);
        prev_pos = s.pos;
    }
    const ProfileSample end = p.sample(p.duration_s());
    CHECK(end.pos == 48.0);
    CHECK(end.vel == 0.0);
    CHECK(end.acc == 0.0);
    const ProfileSample later = p.sample(10.0);
    CHECK(later.pos == 48.0);
    CHECK(later.vel == 0.0);
    CHECK(p.sample(-1.0).pos == 0.0);
}

TEST_CASE("MotionProfile: Stützstellen des Trapezes") {
    TrapezProfile p;
    REQUIRE(p.plan(48.0, 40.0, 80.0));
    CHECK(p.sample(0.25).vel == doctest::Approx(20.0));
    CHECK(p.sample(0.25).pos == doctest::Approx(2.5));
    CHECK(p.sample(0.25).acc == doctest::Approx(80.0));
    CHECK(p.sample(0.5).pos == doctest::Approx(10.0));
    CHECK(p.sample(0.85).vel == doctest::Approx(40.0));
    CHECK(p.sample(0.85).acc == doctest::Approx(0.0));
    CHECK(p.sample(1.2).pos == doctest::Approx(38.0));
    CHECK(p.sample(1.45).vel == doctest::Approx(20.0));
    CHECK(p.sample(1.45).acc == doctest::Approx(-80.0));
}

TEST_CASE("MotionProfile: kurze Strecke wird zum Dreieck") {
    TrapezProfile p;
    REQUIRE(p.plan(5.0, 40.0, 80.0));  // 2·(v_max²/2a) = 20 in > 5 in
    CHECK(p.peak_v() == doctest::Approx(std::sqrt(5.0 * 80.0)));
    CHECK(p.peak_v() < 40.0);
    CHECK(p.duration_s() == doctest::Approx(2.0 * std::sqrt(5.0 / 80.0)));
    CHECK(p.sample(p.duration_s() / 2.0).pos == doctest::Approx(2.5));
    CHECK(p.sample(p.duration_s()).pos == 5.0);
}

TEST_CASE("MotionProfile: negative Strecke ist spiegelbildlich") {
    TrapezProfile a, b;
    REQUIRE(a.plan(30.0, 40.0, 80.0));
    REQUIRE(b.plan(-30.0, 40.0, 80.0));
    CHECK(b.duration_s() == doctest::Approx(a.duration_s()));
    for (double t : {0.1, 0.4, 0.7, 0.9}) {
        CHECK(b.sample(t).pos == doctest::Approx(-a.sample(t).pos));
        CHECK(b.sample(t).vel == doctest::Approx(-a.sample(t).vel));
        CHECK(b.sample(t).acc == doctest::Approx(-a.sample(t).acc));
    }
    CHECK(b.sample(5.0).pos == -30.0);
}

TEST_CASE("MotionProfile: Strecke 0 dauert 0 s") {
    TrapezProfile p;
    REQUIRE(p.plan(0.0, 40.0, 80.0));
    CHECK(p.duration_s() == 0.0);
    CHECK(p.sample(0.0).pos == 0.0);
    CHECK(p.sample(1.0).vel == 0.0);
}

TEST_CASE("MotionProfile: ungültige Grenzen werden abgelehnt, das Profil steht") {
    const double nan = std::numeric_limits<double>::quiet_NaN();
    const double inf = std::numeric_limits<double>::infinity();
    TrapezProfile p;
    CHECK_FALSE(p.plan(10.0, 0.0, 80.0));
    CHECK_FALSE(p.plan(10.0, 40.0, -1.0));
    CHECK_FALSE(p.plan(10.0, nan, 80.0));
    CHECK_FALSE(p.plan(10.0, 40.0, inf));
    CHECK_FALSE(p.plan(nan, 40.0, 80.0));
    CHECK_FALSE(p.plan(inf, 40.0, 80.0));
    CHECK(p.duration_s() == 0.0);
    CHECK(p.sample(0.5).pos == 0.0);
    CHECK(p.sample(0.5).vel == 0.0);
}

TEST_CASE("Vorsteuerung: kS·sgn(v) + kV·v + kA·a") {
    const Feedforward ff{.ks_v = 0.5, .kv_v_per_unit_s = 0.2, .ka_v_per_unit_s2 = 0.01};
    CHECK(ff.volts(10.0, 100.0) == doctest::Approx(0.5 + 2.0 + 1.0));
    CHECK(ff.volts(-10.0, -100.0) == doctest::Approx(-3.5));
    CHECK(ff.volts(10.0, -100.0) == doctest::Approx(0.5 + 2.0 - 1.0));
    CHECK(ff.volts(0.0, 0.0) == 0.0);                          // in Ruhe kein kS
    CHECK(ff.volts(0.0, 50.0) == doctest::Approx(0.5 + 0.5));  // Anfahren aus dem Stand: kS in Beschleunigungsrichtung
}
