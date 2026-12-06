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
