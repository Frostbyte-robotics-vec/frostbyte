#include <cmath>
#include <limits>
#include <string>

#include "core/logger.hpp"
#include "core/units.hpp"
#include "doctest/doctest.h"
#include "estimation/drive_odometry.hpp"
#include "estimation/fallback_odometry.hpp"
#include "estimation/localization.hpp"
#include "fake_localization_hal.hpp"

// D-26 (ADR-018-Nachtrag): Verdachtstakte des IMU ("IMU steht, Antriebsencoder drehen") wirken erst ab
// suspect_min_cycles Takten in Folge; die Encoder-Drehung der Takte davor wird beim Wirksamwerden nachgeholt.
// Alle Zahlen sind Testwerte (nicht aus config/ oder sim_params.json).
using namespace frostbyte;
using namespace frostbyte::test;

namespace {

constexpr double track_in = 12.0;

DriveOdometryParams drive_params(int suspect_min_cycles) {
    DriveOdometryParams p;
    p.track_width_in = track_in;
    p.jump_deg = 10.0;
    p.still_imu_deg = 0.05;
    p.still_encoder_deg = 0.2;
    p.still_cycles = 20;
    p.suspect_min_cycles = suspect_min_cycles;
    return p;
}

// Geradeausfahrt, 0,6 in je Takt (60 in/s). Die Encoder sind ungleich: links +2 %, rechts −2 % (0,115° je Takt, unter
// der Schwelle 0,2°), dazu rechts ein Wackeln von ±0,02 in, das jeden zweiten Takt über die Schwelle hebt (0,21°).
// Das IMU zeigt die Wahrheit: keine Drehung.
struct AsymmetricStraight {
    double left_in = 0.0, right_in = 0.0, true_in = 0.0;
    void step(int cycle) {
        const double jitter_in = cycle % 2 == 0 ? -0.02 : 0.02;
        true_in += 0.6;
        left_in += 0.6 * 1.02;
        right_in += 0.6 * 0.98 + jitter_in;
    }
};

// Drehung auf der Stelle: die Encoder zeigen deg_per_cycle je Takt.
struct SpinEncoders {
    double left_in = 0.0, right_in = 0.0;
    void step(double deg_per_cycle) {
        const double half_in = deg_to_rad(deg_per_cycle) * track_in / 2.0;
        left_in -= half_in;
        right_in += half_in;
    }
};

LocalizationConfig localization_config(int suspect_min_cycles) {
    LocalizationConfig c;
    c.scale.tracking_wheel_diameter_in = 2.0;
    c.scale.drive_wheel_diameter_in = 3.0;
    c.scale.drive_wheel_per_motor_rev = 0.5;
    c.scale.parallel_sign = 1;
    c.scale.perpendicular_sign = 1;
    c.scale.imu_sign = 1;
    c.odometry.geometry = TrackingGeometry{2.5, -3.0};
    c.odometry.drive = drive_params(suspect_min_cycles);
    c.odometry.jump_in = 1.0;
    c.odometry.still_wheel_in = 0.01;
    c.odometry.still_drive_in = 0.1;
    c.odometry.still_cycles = 10;
    c.reset_wait_cycles = 50;
    c.cycle_s = 0.01;
    return c;
}

// Rohwerte einer Drehung auf der Stelle um total_deg (Encoder und Tracking-Räder passend zur Geometrie).
LocalizationInputs spin_inputs(const TrackingGeometry& g, double total_deg, double imu_deg) {
    const double theta = deg_to_rad(total_deg);
    LocalizationInputs in;
    in.left_in = -theta * track_in / 2.0;
    in.right_in = theta * track_in / 2.0;
    in.parallel_in = -theta * g.parallel_y_in;
    in.perpendicular_in = theta * g.perpendicular_x_in;
    in.imu_heading_deg = imu_deg;
    return in;
}

}  // namespace

TEST_CASE(
    "D-26: Geradeausfahrt mit ungleichen Encodern, Kurs driftet mit sofortigem Verdacht und bleibt mit 3 Takten") {
    double head_err_deg[2] = {0.0, 0.0};
    int idx = 0;
    for (int min_cycles : {1, 3}) {
        DriveOdometry odo(drive_params(min_cycles));
        odo.reset(Pose{}, 0.0, 0.0, 0.0);
        AsymmetricStraight s;
        for (int i = 0; i < 500; ++i) {  // 5 s, 300 in
            s.step(i);
            odo.update(s.left_in, s.right_in, 0.0, true);
        }
        CHECK_FALSE(odo.degraded());
        CHECK(odo.suspect_cycles() == 250);  // der Verdacht schlägt in beiden Fällen gleich oft an
        head_err_deg[idx++] = std::fabs(odo.pose().heading_deg);
        if (min_cycles == 3) {
            CHECK(odo.suspect_streaks() == 0);
            CHECK(odo.pose().y_in == doctest::Approx(0.0).epsilon(1e-9));
        }
    }
    MESSAGE("Kursfehler nach 5 s: sofort ", head_err_deg[0], " Grad, ab 3 Takten ", head_err_deg[1], " Grad");
    CHECK(head_err_deg[0] > 5.0);   // der Fehler aus D-25: jeder Verdachtstakt nimmt die vorgetäuschte Drehung
    CHECK(head_err_deg[1] < 0.01);  // das IMU zählt weiter
}

TEST_CASE("D-26: eingefrorenes IMU in einer Drehung, Kurs wird nach 3 Takten nachgeholt und der Ausfall erkannt") {
    DriveOdometry odo(drive_params(3));
    odo.reset(Pose{}, 0.0, 0.0, 0.0);
    SpinEncoders e;
    double max_err_deg = 0.0;
    for (int i = 1; i <= 25; ++i) {
        e.step(1.0);  // wahr: 1° je Takt, das IMU bleibt bei 0 stehen
        odo.update(e.left_in, e.right_in, 0.0, true);
        max_err_deg = std::max(max_err_deg, std::fabs(wrap_deg(odo.pose().heading_deg - i)));
        if (i < 3) {
            CHECK_FALSE(odo.imu_suspect());
            CHECK(odo.pose().heading_deg == doctest::Approx(0.0));
        } else if (i < 20) {
            CHECK(odo.imu_suspect());
            CHECK(odo.pose().heading_deg == doctest::Approx(i));  // im 3. Takt sind die ersten beiden nachgeholt
        }
        CHECK(odo.degraded() == (i >= 20));
    }
    CHECK(odo.fallback_reason() == FallbackReason::imu_frozen);
    CHECK(odo.suspect_streaks() == 1);
    CHECK(odo.pose().heading_deg == doctest::Approx(25.0));
    // Grenze der Wartezeit: höchstens (suspect_min_cycles − 1) Takte Drehung, hier 2 × 1°.
    CHECK(max_err_deg == doctest::Approx(2.0));
}

TEST_CASE("D-26: Verdacht, der sich vor 3 Takten löst, ändert den Kurs nicht (nichts wird nachgeholt)") {
    DriveOdometry odo(drive_params(3));
    odo.reset(Pose{}, 0.0, 0.0, 0.0);
    SpinEncoders e;
    double imu_deg = 0.0;
    for (int round = 0; round < 10; ++round) {
        for (int i = 0; i < 2; ++i) {  // zwei Verdachtstakte: Encoder zeigen 1°, das IMU nichts
            e.step(1.0);
            odo.update(e.left_in, e.right_in, imu_deg, true);
        }
        e.step(0.5);  // normaler Takt
        imu_deg += 0.5;
        odo.update(e.left_in, e.right_in, imu_deg, true);
    }
    CHECK_FALSE(odo.degraded());
    CHECK(odo.suspect_cycles() == 20);
    CHECK(odo.suspect_streaks() == 0);
    CHECK(odo.pose().heading_deg == doctest::Approx(5.0));  // nur das IMU
}

TEST_CASE("D-26: Sprung oder ungültiges IMU mitten im Verdacht holt die aufgelaufene Drehung nach") {
    for (bool invalid : {false, true}) {
        CAPTURE(invalid);
        DriveOdometry odo(drive_params(3));
        odo.reset(Pose{}, 0.0, 0.0, 0.0);
        SpinEncoders e;
        for (int i = 0; i < 2; ++i) {  // zwei Takte steht das IMU, noch nicht wirksam
            e.step(1.0);
            odo.update(e.left_in, e.right_in, 0.0, true);
        }
        CHECK(odo.pose().heading_deg == doctest::Approx(0.0));
        e.step(1.0);
        if (invalid)
            odo.update(e.left_in, e.right_in, std::numeric_limits<double>::quiet_NaN(), false);
        else
            odo.update(e.left_in, e.right_in, 40.0, true);
        CHECK(odo.fallback_reason() == (invalid ? FallbackReason::imu_invalid : FallbackReason::imu_jump));
        CHECK(odo.pose().heading_deg == doctest::Approx(3.0));  // alle drei Takte aus den Encodern
    }
}

TEST_CASE(
    "D-26: FallbackOdometry, Geradeausfahrt mit ungleichen Antriebsencodern, Pose bleibt bei den Tracking-Rädern") {
    double head_err_deg[2] = {0.0, 0.0};
    int idx = 0;
    for (int min_cycles : {1, 3}) {
        FallbackOdometryParams p = localization_config(min_cycles).odometry;
        FallbackOdometry odo(p);
        odo.reset(Pose{}, 0.0, 0.0, 0.0, 0.0, 0.0);
        AsymmetricStraight s;
        for (int i = 0; i < 500; ++i) {
            s.step(i);
            odo.update(s.left_in, s.right_in, s.true_in, true, 0.0, true, 0.0, true);
        }
        CHECK_FALSE(odo.degraded());
        CHECK(odo.imu_suspect_cycles() == 250);
        head_err_deg[idx++] = std::fabs(odo.pose().heading_deg);
        if (min_cycles == 3) {
            CHECK(odo.imu_suspect_streaks() == 0);
            CHECK(odo.pose().x_in == doctest::Approx(300.0));
            CHECK(std::fabs(odo.pose().y_in) < 0.01);
        }
    }
    CHECK(head_err_deg[0] > 5.0);
    CHECK(head_err_deg[1] < 0.01);
}

TEST_CASE("D-26: FallbackOdometry erkennt ein eingefrorenes IMU mit 3 Takten weiterhin, Kursfehler < 1 Grad danach") {
    const LocalizationConfig c = localization_config(3);
    FallbackOdometry odo(c.odometry);
    odo.reset(Pose{}, 0.0, 0.0, 0.0, 0.0, 0.0);
    for (int i = 1; i <= 30; ++i) {
        const LocalizationInputs in = spin_inputs(c.odometry.geometry, 1.0 * i, 0.0);
        odo.update(in.left_in, in.right_in, in.parallel_in, true, in.perpendicular_in, true, in.imu_heading_deg, true);
        if (i >= 3)
            CHECK(std::fabs(wrap_deg(odo.pose().heading_deg - i)) < 1.0);
    }
    CHECK(odo.fallback_reason() == TrackedFallbackReason::imu);
    CHECK(odo.imu_suspect_streaks() == 1);
    CHECK(std::hypot(odo.pose().x_in, odo.pose().y_in) < 0.5);
}

TEST_CASE("D-26: Localization schreibt ODO:SUSPECT einmal, wenn ein Verdacht wirksam wird, vor ODO:FALLBACK") {
    const LocalizationConfig c = localization_config(3);
    Localization loc(c);
    REQUIRE(loc.ready());
    REQUIRE(loc.reset(Pose{}, spin_inputs(c.odometry.geometry, 0.0, 0.0)));
    FakeLog log;

    // Zwei Verdachtstakte, dann dreht das IMU wieder mit: kein Token.
    loc.update(spin_inputs(c.odometry.geometry, 1.0, 0.0));
    loc.update(spin_inputs(c.odometry.geometry, 2.0, 0.0));
    loc.update(spin_inputs(c.odometry.geometry, 3.0, 1.0));
    CHECK(loc.imu_suspect_cycles() == 2);
    CHECK(loc.pending_suspect_event() == nullptr);
    LogRecord quiet;
    CHECK(record_with_localization(log, quiet, loc));
    CHECK(std::string(log.last.event).empty());

    // Jetzt bleibt das IMU stehen: im dritten Takt wird der Verdacht wirksam.
    for (int i = 4; i <= 5; ++i)
        loc.update(spin_inputs(c.odometry.geometry, 1.0 * i, 1.0));
    CHECK(loc.pending_suspect_event() == nullptr);
    loc.update(spin_inputs(c.odometry.geometry, 6.0, 1.0));
    REQUIRE(loc.pending_suspect_event() != nullptr);

    // Abgelehnte Zeile: Token bleibt offen.
    log.accept = false;
    LogRecord dropped;
    CHECK_FALSE(record_with_localization(log, dropped, loc));
    CHECK(loc.pending_suspect_event() != nullptr);
    log.accept = true;
    LogRecord row;
    CHECK(record_with_localization(log, row, loc));
    CHECK(std::string(log.last.event) == "ODO:SUSPECT");
    CHECK(loc.pending_suspect_event() == nullptr);

    // Die Folge läuft weiter: kein zweites Token, bis der Ausfall bestätigt ist.
    for (int i = 7; i <= 22; ++i)
        loc.update(spin_inputs(c.odometry.geometry, 1.0 * i, 1.0));
    CHECK_FALSE(loc.degraded());
    LogRecord during;
    CHECK(record_with_localization(log, during, loc));
    CHECK(std::string(log.last.event).empty());
    loc.update(spin_inputs(c.odometry.geometry, 23.0, 1.0));  // 20. Takt in Folge
    REQUIRE(loc.degraded());
    LogRecord fallback;
    CHECK(record_with_localization(log, fallback, loc));
    CHECK(std::string(log.last.event) == "ODO:FALLBACK:IMU");
}

TEST_CASE("D-26: Verdacht und Rückfall in derselben Logzeile, ODO:SUSPECT zuerst; Reset löscht das Token") {
    LocalizationConfig c = localization_config(3);
    c.odometry.drive.still_cycles = 3;  // Verdacht wird im selben Takt wirksam und bestätigt
    Localization loc(c);
    REQUIRE(loc.reset(Pose{}, spin_inputs(c.odometry.geometry, 0.0, 0.0)));
    for (int i = 1; i <= 3; ++i)
        loc.update(spin_inputs(c.odometry.geometry, 1.0 * i, 0.0));
    REQUIRE(loc.degraded());
    FakeLog log;
    LogRecord row;
    CHECK(record_with_localization(log, row, loc));
    CHECK(std::string(log.last.event) == "ODO:SUSPECT;ODO:FALLBACK:IMU");

    Localization again(localization_config(3));
    REQUIRE(again.reset(Pose{}, spin_inputs(c.odometry.geometry, 0.0, 0.0)));
    for (int i = 1; i <= 3; ++i)
        again.update(spin_inputs(c.odometry.geometry, 1.0 * i, 0.0));
    REQUIRE(again.pending_suspect_event() != nullptr);
    again.request_reset(Pose{});
    CHECK(again.pending_suspect_event() == nullptr);
}

TEST_CASE("D-26: Localization ist nicht bereit, wenn suspect_min_cycles außerhalb von 1..still_cycles liegt") {
    CHECK(Localization(localization_config(1)).ready());
    CHECK(Localization(localization_config(20)).ready());
    CHECK_FALSE(Localization(localization_config(0)).ready());
    CHECK_FALSE(Localization(localization_config(21)).ready());
}
