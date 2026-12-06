#include <cmath>
#include <limits>
#include <string>

#include "config/runner.hpp"
#include "config/stacker.hpp"
#include "doctest/doctest.h"
#include "estimation/fallback_odometry.hpp"
#include "estimation/localization.hpp"
#include "estimation/odometry.hpp"
#include "estimation/wall_reset.hpp"
#include "estimation/wall_reset_step.hpp"

// D-21: Wand-Reset setzt eine Koordinate der Pose, ohne Bezugswerte, Rückfall oder GPS-Korrektur anzufassen.
// Alle Zahlen sind Testwerte, nicht aus config/.
using namespace frostbyte;

namespace {

LocalizationConfig base_config() {
    LocalizationConfig c;
    c.scale = SensorScale{.tracking_wheel_diameter_in = 2.0,
                          .drive_wheel_diameter_in = 3.0,
                          .drive_wheel_per_motor_rev = 0.5,
                          .parallel_sign = 1,
                          .perpendicular_sign = 1,
                          .imu_sign = 1};
    c.odometry.geometry = TrackingGeometry{2.5, -3.0};
    c.odometry.drive = DriveOdometryParams{12.0, 3.0, 0.05, 0.2, 20};
    c.odometry.jump_in = 1.0;
    c.odometry.still_wheel_in = 0.01;
    c.odometry.still_drive_in = 0.1;
    c.odometry.still_cycles = 1000;
    c.reset_wait_cycles = 50;
    c.cycle_s = 0.01;
    return c;
}

LocalizationInputs straight(double total_in) {
    LocalizationInputs in;
    in.left_in = in.right_in = in.parallel_in = total_in;
    return in;
}

WallFix accepted(WallAxis axis, double jump_in) {
    WallFix f;
    f.result = WallResult::accepted;
    f.axis = axis;
    f.jump_in = jump_in;
    return f;
}

}  // namespace

TEST_CASE("TrackingOdometry::set_pose: nur die Pose, Bezugswerte bleiben (kein Sprung im nächsten Takt)") {
    TrackingOdometry odo(TrackingGeometry{0.0, 0.0});
    odo.reset(Pose{}, 100.0, 50.0, 30.0);
    odo.update(101.0, 50.0, 30.0);
    odo.set_pose(Pose{1.0, 7.0, 0.0});
    odo.update(102.0, 50.0, 30.0);
    CHECK(odo.pose().x_in == doctest::Approx(2.0));
    CHECK(odo.pose().y_in == doctest::Approx(7.0));
}

TEST_CASE("FallbackOdometry::set_pose: aktive und Schattenodometrie folgen, Rückfall bleibt") {
    FallbackOdometryParams p{
        TrackingGeometry{0.0, 0.0}, DriveOdometryParams{12.0, 3.0, 0.05, 0.2, 20}, 1.0, 0.01, 0.1, 1000};
    FallbackOdometry odo(p);
    odo.reset(Pose{}, 0.0, 0.0, 0.0, 0.0, 0.0);
    odo.update(1.0, 1.0, 1.0, true, 0.0, true, 0.0);
    odo.set_pose(Pose{1.0, 5.0, 0.0});
    odo.update(2.0, 2.0, 2.0, true, 0.0, true, 0.0);
    CHECK_FALSE(odo.degraded());
    CHECK(odo.pose().x_in == doctest::Approx(2.0));
    CHECK(odo.pose().y_in == doctest::Approx(5.0));
    // im Rückfall (Parallelrad weg) rechnet die Encoder-Odometrie von der gesetzten Pose weiter
    odo.update(3.0, 3.0, 0.0, false, 0.0, true, 0.0);
    REQUIRE(odo.degraded());
    odo.set_pose(Pose{3.0, -4.0, 0.0});
    odo.update(4.0, 4.0, 0.0, false, 0.0, true, 0.0);
    CHECK(odo.degraded());
    CHECK(odo.pose().x_in == doctest::Approx(4.0));
    CHECK(odo.pose().y_in == doctest::Approx(-4.0));
}

TEST_CASE("Localization::apply_wall_fix: angenommen verschiebt genau eine Achse, sonst nichts") {
    Localization loc(base_config());
    CHECK_FALSE(loc.apply_wall_fix(accepted(WallAxis::y, 1.0)));  // vor dem Start: nichts
    REQUIRE(loc.reset(Pose{10.0, 20.0, 0.0}, straight(0.0)));
    loc.update(straight(1.0));
    CHECK(loc.apply_wall_fix(accepted(WallAxis::y, -1.5)));
    CHECK(loc.pose().x_in == doctest::Approx(11.0));
    CHECK(loc.pose().y_in == doctest::Approx(18.5));
    CHECK(loc.pose().heading_deg == doctest::Approx(0.0));
    CHECK(loc.apply_wall_fix(accepted(WallAxis::x, 0.5)));
    CHECK(loc.pose().x_in == doctest::Approx(11.5));
    loc.update(straight(2.0));  // weiter ohne Sprung von der neuen Pose
    CHECK(loc.pose().x_in == doctest::Approx(12.5));
    CHECK(loc.pose().y_in == doctest::Approx(18.5));
    CHECK_FALSE(loc.degraded());

    WallFix rejected = accepted(WallAxis::x, 5.0);
    rejected.result = WallResult::jump;
    CHECK_FALSE(loc.apply_wall_fix(rejected));
    CHECK(loc.pose().x_in == doctest::Approx(12.5));
    WallFix nan_fix = accepted(WallAxis::x, std::numeric_limits<double>::quiet_NaN());
    CHECK_FALSE(loc.apply_wall_fix(nan_fix));
    CHECK(std::isfinite(loc.pose().x_in));
    CHECK_FALSE(loc.apply_wall_fix(accepted(WallAxis::none, 1.0)));
}

TEST_CASE("Localization mit GPS: Wand-Reset wirkt sofort auf die benutzte Pose, GPS-Korrektur bleibt") {
    LocalizationConfig c = base_config();
    c.gps = GpsConfig{.enabled = true,
                      .mount = GpsMount{},
                      .fusion = GpsFusionParams{.max_error_in = 3.0,
                                                .max_speed_in_s = 20.0,
                                                .gate_in = 15.0,
                                                .position_gain = 0.1,
                                                .heading_gain = 0.0,
                                                .resync_samples = 1000}};
    Localization loc(c);
    REQUIRE(loc.reset(Pose{}, straight(0.0)));
    LocalizationInputs in = straight(0.0);
    in.gps = GpsReading{.valid = true, .x_in = 0.0, .y_in = 4.0, .heading_deg = 0.0, .error_in = 1.0};
    for (int i = 0; i < 50; ++i)
        loc.update(in);
    const double corr_y = loc.pose().y_in - loc.odometry_pose().y_in;
    REQUIRE(corr_y > 3.9);
    // Wand sagt: wir stehen bei y = 6 (GPS meint 4)
    const double jump = 6.0 - loc.pose().y_in;
    REQUIRE(loc.apply_wall_fix(accepted(WallAxis::y, jump)));
    CHECK(loc.pose().y_in == doctest::Approx(6.0));  // sofort, nicht erst im nächsten Takt
    CHECK(loc.pose().y_in - loc.odometry_pose().y_in == doctest::Approx(corr_y));  // Korrektur unverändert
    loc.update(in);  // GPS bei 4 liegt im Tor: angenommen, zieht mit Verstärkung 0,1 von 6 Richtung 4
    CHECK(loc.gps_result() == GpsResult::accepted);
    CHECK(loc.pose().y_in == doctest::Approx(5.8));
}

TEST_CASE("sensors_supported: bis 4 Distanzsensoren") {
    CHECK(sensors_supported(SensorSuite{.imu_count = 1, .distance_count = 4}));
    CHECK_FALSE(sensors_supported(SensorSuite{.imu_count = 1, .distance_count = 5}));
    CHECK_FALSE(sensors_supported(SensorSuite{.imu_count = 1, .distance_count = -1}));
}

TEST_CASE("config: Distanzsensoren je Roboter (Einbaulage nicht gemessen, Schwellen sinnvoll)") {
    for (const DistanceConfig* d : {&config::stacker::distance, &config::runner::distance}) {
        CHECK(distance_params_valid(d->wall));
        CHECK(d->samples > 0);
        for (const DistanceMount& m : d->mount)
            CHECK_FALSE(distance_mount_valid(m));  // TODO(HW): NaN bis gemessen
    }
    CHECK(config::stacker::sensors.distance_count == 0);
    CHECK(config::runner::sensors.distance_count == 0);
}

namespace {
// Rechter Sensor 6 in neben der Mitte, blickt nach rechts; synthetisches Feld ±50 in.
DistanceConfig step_config() {
    DistanceConfig d;
    const double nan_v = std::numeric_limits<double>::quiet_NaN();
    d.mount[0] = DistanceMount{nan_v, nan_v, 0.0};
    d.mount[1] = DistanceMount{nan_v, nan_v, 180.0};
    d.mount[2] = DistanceMount{nan_v, nan_v, 90.0};
    d.mount[3] = DistanceMount{0.0, -6.0, -90.0};
    d.wall = WallResetParams{.min_range_in = 1.0,
                             .max_range_in = 60.0,
                             .max_angle_deg = 15.0,
                             .max_jump_in = 3.0,
                             .corner_margin_in = 4.0,
                             .min_confidence = 20};
    d.samples = 5;
    return d;
}
hal::DistanceReading dist(double d_in) { return hal::DistanceReading{true, d_in, 50}; }
}  // namespace

TEST_CASE("WallResetStep: Median aus 5 gültigen Messungen, Ausreißer und Aussetzer stören nicht, Pose rückt nach") {
    Localization loc(base_config());
    REQUIRE(loc.reset(Pose{0.0, 0.0, 0.0}, straight(0.0)));  // Wand bei y = -50, Sensor bei y = -6
    WallResetStep step;
    step.begin(step_config(), 50.0, DistanceSide::right, true, loc);
    CHECK(step.state() == WallStepState::running);
    const hal::DistanceReading seq[] = {
        dist(45.0), hal::DistanceReading{}, dist(10.0) /* Ausreißer */, dist(45.2), dist(44.8), dist(45.0)};
    WallStepState st = WallStepState::running;
    for (const hal::DistanceReading& r : seq)
        st = step.update(r, loc);
    REQUIRE(st == WallStepState::accepted);  // Median von 45, 10, 45.2, 44.8, 45 = 45 -> y = -50 + 45 + 6 = 1
    CHECK(loc.pose().y_in == doctest::Approx(1.0));
    CHECK(std::string(step.token()) == "WALL:ACCEPTED:Y:+1.00");
    CHECK(step.update(dist(30.0), loc) == WallStepState::accepted);  // entschieden ist entschieden
    CHECK(loc.pose().y_in == doctest::Approx(1.0));
}

TEST_CASE("WallResetStep: Timeout entscheidet mit den bisherigen Messungen; keine Messung -> INVALID") {
    Localization loc(base_config());
    REQUIRE(loc.reset(Pose{}, straight(0.0)));
    WallResetStep step;
    step.begin(step_config(), 50.0, DistanceSide::right, true, loc);
    step.update(dist(44.0), loc);
    step.update(dist(44.4), loc);
    CHECK(step.finish(loc) == WallStepState::accepted);
    CHECK(loc.pose().y_in == doctest::Approx(0.2));  // Median 44,2 in: 0,2 in weiter von der Wand (y = -50)

    step.begin(step_config(), 50.0, DistanceSide::right, true, loc);
    step.update(hal::DistanceReading{}, loc);
    CHECK(step.finish(loc) == WallStepState::rejected);
    CHECK(std::string(step.token()) == "WALL:REJECTED:INVALID");
}

TEST_CASE("WallResetStep: verdeckter Sensor -> JUMP, Pose bleibt; kein Sensor / keine Lokalisierung sofort abgelehnt") {
    Localization loc(base_config());
    REQUIRE(loc.reset(Pose{}, straight(0.0)));
    WallResetStep step;
    step.begin(step_config(), 50.0, DistanceSide::right, true, loc);
    for (int i = 0; i < 5; ++i)
        step.update(dist(20.0), loc);  // Objekt 24 in vor der Wand
    CHECK(step.state() == WallStepState::rejected);
    CHECK(std::string(step.token()) == "WALL:REJECTED:JUMP");
    CHECK(loc.pose().y_in == 0.0);

    step.begin(step_config(), 50.0, DistanceSide::left, true, loc);  // Einbaulage links nicht gemessen
    CHECK(step.state() == WallStepState::rejected);
    CHECK(std::string(step.token()) == "WALL:REJECTED:NO_SENSOR");
    step.begin(step_config(), 50.0, DistanceSide::right, false, loc);  // kein Gerät
    CHECK(std::string(step.token()) == "WALL:REJECTED:NO_SENSOR");

    Localization idle(base_config());
    step.begin(step_config(), 50.0, DistanceSide::right, true, idle);
    CHECK(step.state() == WallStepState::rejected);
    CHECK(std::string(step.token()) == "WALL:REJECTED:NO_LOCALIZATION");
}
