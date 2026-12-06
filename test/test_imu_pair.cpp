#include <cmath>
#include <limits>
#include <string>

#include "core/units.hpp"
#include "doctest/doctest.h"
#include "estimation/imu_pair.hpp"

// D-19: zwei IMUs -> ein Heading (Mittelwert), Widerspruch und Ausfall einer IMU -> weiter mit der anderen.
// Alle Zahlen sind Testwerte (synthetisch), nicht aus config/ oder sim_params.json.
using namespace frostbyte;

namespace {

constexpr double nan_v = std::numeric_limits<double>::quiet_NaN();
constexpr double track_in = 12.0;

ImuPairParams params() {
    ImuPairParams p;
    p.watch = DriveOdometryParams{track_in, 3.0, 0.05, 0.2, 20};
    p.disagree_deg = 4.0;
    return p;
}

// Antriebsencoder für eine Drehung auf der Stelle um heading_deg (gegen den Uhrzeigersinn positiv).
struct Wheels {
    double left_in = 0.0;
    double right_in = 0.0;
    static Wheels turned(double heading_deg) {
        const double arc_in = deg_to_rad(heading_deg) * track_in / 2.0;
        return Wheels{-arc_in, arc_in};
    }
};

// Läuft eine Drehung in Schritten von step_deg; IMU 1 und IMU 2 messen Wahrheit + eigener Versatz + eigene Drift je Takt.
struct Rig {
    ImuPair pair{params()};
    double truth_deg = 0.0;
    double off1 = 0.0, off2 = 0.0;
    double drift1 = 0.0, drift2 = 0.0;  // Grad je Takt
    double err1 = 0.0, err2 = 0.0;
    int k = 0;

    double h1() const { return wrap_deg(truth_deg + off1 + err1); }
    double h2() const { return wrap_deg(truth_deg + off2 + err2); }

    void start(double truth, double o1, double o2) {
        truth_deg = truth;
        off1 = o1;
        off2 = o2;
        const Wheels w = Wheels::turned(truth_deg);
        pair.reset(w.left_in, w.right_in, h1(), true, h2(), true);
    }
    void step(double step_deg, bool v1 = true, bool v2 = true) {
        truth_deg += step_deg;
        err1 += drift1;
        err2 += drift2;
        const Wheels w = Wheels::turned(truth_deg);
        pair.update(w.left_in, w.right_in, v1 ? h1() : nan_v, v1, v2 ? h2() : nan_v, v2);
        ++k;
    }
};

double heading_error(double a, double b) { return std::fabs(wrap_deg(a - b)); }

}  // namespace

TEST_CASE("ImuPair: Mittelwert beider IMUs, Nullpunkt beim Reset = IMU 1, unterschiedlicher Einbau-Nullpunkt egal") {
    Rig rig;
    rig.start(10.0, 0.0, 77.0);  // IMU 2 zeigt beim Start einen ganz anderen Wert
    CHECK(rig.pair.valid());
    CHECK(rig.pair.heading_deg() == doctest::Approx(10.0));
    rig.err1 = 1.0;  // IMU 1 misst 1° zu viel, IMU 2 genau
    rig.step(0.0);
    CHECK(rig.pair.heading_deg() == doctest::Approx(10.5));
    CHECK(rig.pair.reason() == ImuPairReason::none);
    CHECK_FALSE(rig.pair.single());
}

TEST_CASE("ImuPair: Mittelung über den Umbruch ±180° (Roboter bei 180°, IMUs ±0,5° auseinander)") {
    Rig rig;
    rig.start(170.0, 0.0, 0.0);
    rig.err1 = 0.5;
    rig.err2 = -0.5;
    for (int i = 0; i < 20; ++i)
        rig.step(1.0);  // 170° -> 190° = -170°, IMU 1 und IMU 2 stehen zeitweise auf verschiedenen Seiten des Umbruchs
    CHECK(rig.pair.reason() == ImuPairReason::none);
    CHECK(heading_error(rig.pair.heading_deg(), -170.0) < 1e-9);
    // genau auf dem Umbruch: IMU 1 bei 179,9°, IMU 2 bei -179,9° -> Mittel 180°, nicht 0°
    Rig edge;
    edge.start(179.0, 0.0, 0.0);
    edge.err1 = -0.1;
    edge.err2 = 0.1;
    edge.step(1.0);  // Wahrheit 180°: IMU 1 179,9°, IMU 2 -179,9°
    CHECK(heading_error(edge.pair.heading_deg(), 180.0) < 1e-9);
}

TEST_CASE("ImuPair: eine IMU fällt aus -> sofort weiter mit der anderen, Heading springt nicht") {
    for (int which = 1; which <= 2; ++which) {
        CAPTURE(which);
        Rig rig;
        rig.start(0.0, 0.0, 30.0);
        rig.err1 = 1.0;  // Mittel liegt 0,5° über der Wahrheit
        rig.step(0.0);
        const double before = rig.pair.heading_deg();
        rig.step(0.0, which != 1, which != 2);
        CHECK(rig.pair.valid());
        CHECK(rig.pair.single());
        CHECK(rig.pair.reason() == (which == 1 ? ImuPairReason::imu1_invalid : ImuPairReason::imu2_invalid));
        CHECK(rig.pair.heading_deg() == doctest::Approx(before));  // kein halber Versatz als Sprung
        // danach folgt das Heading der verbleibenden IMU
        rig.step(5.0, which != 1, which != 2);
        CHECK(rig.pair.heading_deg() == doctest::Approx(before + 5.0));
        // die ausgefallene IMU kommt zurück: bleibt draußen (endgültig bis reset)
        rig.step(0.0);
        CHECK(rig.pair.single());
    }
}

TEST_CASE("ImuPair: Sprung einer IMU -> im selben Takt nur die andere, Grund imu2_jump") {
    Rig rig;
    rig.start(0.0, 0.0, 0.0);
    rig.step(1.0);
    const double before = rig.pair.heading_deg();
    rig.err2 = 30.0;
    rig.step(1.0);
    CHECK(rig.pair.reason() == ImuPairReason::imu2_jump);
    CHECK(rig.pair.heading_deg() == doctest::Approx(before + 1.0));  // der Sprungtakt geht nicht halb ins Heading
}

TEST_CASE("ImuPair: IMU friert ein -> Verdachtstakte nur mit der anderen, dann Grund imu1_frozen") {
    Rig rig;
    rig.start(0.0, 0.0, 0.0);
    const double step = 0.5;  // Encoder drehen deutlich, eine eingefrorene IMU steht
    for (int i = 0; i < 25; ++i) {
        rig.err1 -= step;  // IMU 1 bleibt stehen
        rig.step(step);
        CHECK(heading_error(rig.pair.heading_deg(), rig.truth_deg) < 1e-9);  // nie ein halbes Einfrieren
    }
    CHECK(rig.pair.reason() == ImuPairReason::imu1_frozen);
    CHECK(rig.pair.valid());
}

TEST_CASE("ImuPair: langsame Drift einer IMU -> Widerspruch, die zur Encoder-Drehung passende IMU bleibt") {
    for (int which = 1; which <= 2; ++which) {
        CAPTURE(which);
        Rig rig;
        rig.start(0.0, 0.0, 0.0);
        (which == 1 ? rig.drift1 : rig.drift2) =
            0.01;  // 1° je Sekunde: unter jump/still, nur der Widerspruch fällt auf
        double last_mean = 0.0;
        for (int i = 0; i < 1000 && !rig.pair.single(); ++i) {
            last_mean = rig.pair.heading_deg();
            rig.step(0.2);
        }
        REQUIRE(rig.pair.single());
        CHECK(rig.pair.reason() == (which == 1 ? ImuPairReason::imu1_drift : ImuPairReason::imu2_drift));
        // Schwelle 4° -> die Mittelung lag zuletzt knapp 2° daneben; im Umschalttakt kein Sprung, nur der Zuwachs
        CHECK(heading_error(rig.pair.heading_deg(), last_mean + 0.2) < 1e-9);
        CHECK(rig.k == doctest::Approx(400).epsilon(0.01));
    }
}

TEST_CASE("ImuPair: Widerspruch entschieden gegen den Anker, nicht gegen die Encoder seit dem Reset") {
    // Encoder messen 5 % zu wenig Drehung (Schlupf): seit dem Reset liegen sie weit daneben, seit dem Anker kaum.
    ImuPair pair{params()};
    pair.reset(0.0, 0.0, 0.0, true, 0.0, true);
    double truth = 0.0, h2_err = 0.0;
    for (int i = 0; i < 2000 && !pair.single(); ++i) {
        truth += 0.3;
        if (i >= 1500)
            h2_err -= 0.1;  // IMU 2 driftet erst spät, und zwar in Richtung der (zu kleinen) Encoder-Drehung
        const Wheels w = Wheels::turned(truth * 0.95);
        pair.update(w.left_in, w.right_in, wrap_deg(truth), true, wrap_deg(truth + h2_err), true);
    }
    REQUIRE(pair.single());
    CHECK(pair.reason() == ImuPairReason::imu2_drift);
}

TEST_CASE("ImuPair: Gleichstand im Widerspruch -> IMU 1 bleibt (festgelegt)") {
    ImuPair pair{params()};
    pair.reset(0.0, 0.0, 0.0, true, 0.0, true);
    // Roboter steht, beide IMUs driften gleich schnell gegeneinander: beide gleich weit von den Encodern
    double e = 0.0;
    for (int i = 0; i < 1000 && !pair.single(); ++i) {
        e += 0.01;
        pair.update(0.0, 0.0, wrap_deg(e), true, wrap_deg(-e), true);
    }
    REQUIRE(pair.single());
    CHECK(pair.reason() == ImuPairReason::imu2_drift);
}

TEST_CASE("ImuPair: beide IMUs fallen aus -> ungültig (darunter entscheidet die Odometrie)") {
    Rig rig;
    rig.start(0.0, 0.0, 0.0);
    rig.step(0.0, false, false);
    CHECK_FALSE(rig.pair.valid());
    Rig later;
    later.start(0.0, 0.0, 0.0);
    later.step(0.0, false, true);
    REQUIRE(later.pair.single());
    later.step(0.0, false, false);
    CHECK_FALSE(later.pair.valid());
    CHECK(later.pair.reason() == ImuPairReason::imu1_invalid);  // erster Befund bleibt
}

TEST_CASE("ImuPair: Reset mit einer ungültigen IMU startet mit der anderen; reset hebt alles auf") {
    ImuPair pair{params()};
    pair.reset(0.0, 0.0, 15.0, true, nan_v, false);
    CHECK(pair.valid());
    CHECK(pair.single());
    CHECK(pair.reason() == ImuPairReason::imu2_invalid);
    CHECK(pair.heading_deg() == doctest::Approx(15.0));
    pair.reset(0.0, 0.0, nan_v, false, 40.0, true);
    CHECK(pair.reason() == ImuPairReason::imu1_invalid);
    CHECK(pair.heading_deg() == doctest::Approx(40.0));
    pair.reset(0.0, 0.0, nan_v, false, nan_v, false);
    CHECK_FALSE(pair.valid());
    pair.reset(0.0, 0.0, 1.0, true, 2.0, true);
    CHECK(pair.valid());
    CHECK_FALSE(pair.single());
    CHECK(pair.reason() == ImuPairReason::none);
}

TEST_CASE("imu_pair_token: jeder Grund hat ein eigenes Token mit Präfix IMU:SINGLE:") {
    CHECK(imu_pair_token(ImuPairReason::none) == nullptr);
    const ImuPairReason all[] = {ImuPairReason::imu1_invalid, ImuPairReason::imu1_jump,    ImuPairReason::imu1_frozen,
                                 ImuPairReason::imu1_drift,   ImuPairReason::imu2_invalid, ImuPairReason::imu2_jump,
                                 ImuPairReason::imu2_frozen,  ImuPairReason::imu2_drift};
    for (ImuPairReason a : all) {
        REQUIRE(imu_pair_token(a) != nullptr);
        CHECK(std::string(imu_pair_token(a)).rfind("IMU:SINGLE:IMU", 0) == 0);
        for (ImuPairReason b : all)
            if (a != b)
                CHECK(std::string(imu_pair_token(a)) != std::string(imu_pair_token(b)));
    }
    CHECK(std::string(imu_pair_token(ImuPairReason::imu2_jump)) == "IMU:SINGLE:IMU2_JUMP");
}
