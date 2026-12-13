#include <cmath>
#include <limits>
#include <string>

#include "config/robot_a.hpp"
#include "config/robot_b.hpp"
#include "core/logger.hpp"
#include "core/units.hpp"
#include "doctest/doctest.h"
#include "estimation/localization.hpp"
#include "fake_localization_hal.hpp"

// D-28: Localization mit zwei Parallelrädern (ParallelPair davor). Testwerte, nicht aus config/.
using namespace frostbyte;
using namespace frostbyte::test;

namespace {

constexpr double nan_v = std::numeric_limits<double>::quiet_NaN();
constexpr double ya = 5.0, yb = -3.0, xq = -3.0, track = 12.0;

LocalizationConfig loc_config(bool two, double y_first = ya) {
    LocalizationConfig c;
    c.scale = SensorScale{.tracking_wheel_diameter_in = 2.0,
                          .drive_wheel_diameter_in = 3.0,
                          .drive_wheel_per_motor_rev = 0.5,
                          .parallel_sign = 1,
                          .perpendicular_sign = 1,
                          .imu_sign = 1,
                          .parallel2_sign = 1};
    c.odometry.geometry = TrackingGeometry{y_first, xq};
    c.odometry.drive = DriveOdometryParams{track, 3.0, 0.05, 0.2, 20};
    c.odometry.jump_in = 1.0;
    c.odometry.still_wheel_in = 0.01;
    c.odometry.still_drive_in = 0.1;
    c.odometry.still_cycles = 10;
    c.reset_wait_cycles = 50;
    c.cycle_s = 0.01;
    c.parallel2 = ParallelPairConfig{.enabled = two, .y_in = yb};
    return c;
}

// Bewegung: Vorwärtssumme fwd, Drehung th (rad). Räder messen fwd - th*y, Querrad th*xq.
LocalizationInputs at(double fwd, double th) {
    LocalizationInputs in;
    in.left_in = fwd - th * track / 2.0;
    in.right_in = fwd + th * track / 2.0;
    in.parallel_in = fwd - th * ya;
    in.parallel2_in = fwd - th * yb;
    in.perpendicular_in = th * xq;
    in.imu_heading_deg = wrap_deg(rad_to_deg(th));
    return in;
}

}  // namespace

TEST_CASE("sensors_supported und config: 1 oder 2 Parallelräder, zweites nur mit parallel_count = 2 geprüft") {
    CHECK(sensors_supported(SensorSuite{.parallel_count = 1}));
    CHECK(sensors_supported(SensorSuite{.parallel_count = 2}));
    CHECK_FALSE(sensors_supported(SensorSuite{.parallel_count = 0}));
    CHECK_FALSE(sensors_supported(SensorSuite{.parallel_count = 3}));
    LocalizationConfig one = loc_config(false);
    one.scale.parallel2_sign = 0;
    one.parallel2.y_in = nan_v;
    CHECK(Localization(one).ready());
    CHECK(Localization(loc_config(true)).ready());
    LocalizationConfig bad = loc_config(true);
    bad.scale.parallel2_sign = 0;
    CHECK_FALSE(Localization(bad).ready());
    bad = loc_config(true);
    bad.parallel2.y_in = nan_v;
    CHECK_FALSE(Localization(bad).ready());
    CHECK_FALSE(Localization(loc_config(true, yb)).ready());  // beide Räder an derselben Stelle: kein Paar
    CHECK(config::robot_a::localization.parallel2.enabled == (config::robot_a::sensors.parallel_count == 2));
    CHECK(config::robot_b::localization.parallel2.enabled == (config::robot_b::sensors.parallel_count == 2));
}

TEST_CASE("Localization mit einem Parallelrad: Werte des zweiten werden nicht angesehen (bit-gleich)") {
    Localization a(loc_config(false)), b(loc_config(false));
    a.reset(Pose{}, at(0.0, 0.0));
    LocalizationInputs j = at(0.0, 0.0);
    j.parallel2_valid = false;
    j.parallel2_in = nan_v;
    REQUIRE(b.reset(Pose{}, j));
    for (int i = 1; i <= 60; ++i) {
        a.update(at(0.2 * i, deg_to_rad(0.3 * i)));
        LocalizationInputs in = at(0.2 * i, deg_to_rad(0.3 * i));
        in.parallel2_in = 77.0 * i;
        in.parallel2_valid = i % 3 == 0;
        b.update(in);
    }
    CHECK(a.pose().x_in == b.pose().x_in);
    CHECK(a.pose().y_in == b.pose().y_in);
    CHECK(b.pending_parallel_event() == nullptr);
}

TEST_CASE("Localization mit zwei Parallelrädern: gleiche Pose wie ein Rad bei y_mid (Bogen und Drehung)") {
    Localization two(loc_config(true));
    Localization mid(loc_config(false, (ya + yb) / 2.0));
    REQUIRE(two.reset(Pose{3.0, -2.0, 30.0}, at(0.0, 0.0)));
    LocalizationInputs m0 = at(0.0, 0.0);
    m0.parallel_in = 0.0;
    REQUIRE(mid.reset(Pose{3.0, -2.0, 30.0}, m0));
    for (int i = 1; i <= 120; ++i) {
        const double fwd = 0.25 * i, th = deg_to_rad(i <= 60 ? 0.5 * i : 30.0 + 1.0 * (i - 60));
        two.update(at(fwd, th));
        LocalizationInputs m = at(fwd, th);
        m.parallel_in = fwd - th * (ya + yb) / 2.0;
        mid.update(m);
    }
    CHECK_FALSE(two.degraded());
    CHECK(two.pose().x_in == doctest::Approx(mid.pose().x_in));
    CHECK(two.pose().y_in == doctest::Approx(mid.pose().y_in));
    CHECK(two.pose().heading_deg == doctest::Approx(mid.pose().heading_deg));
}

TEST_CASE("Localization: ein Parallelrad springt -> nur ODO:SINGLE, kein Rückfall; beide weg -> ODO:FALLBACK") {
    Localization loc(loc_config(true));
    loc.reset(Pose{}, at(0.0, 0.0));
    loc.update(at(0.2, 0.0));
    LocalizationInputs bad = at(0.4, 0.0);
    bad.parallel2_in += 5.0;
    loc.update(bad);
    CHECK_FALSE(loc.degraded());
    CHECK(loc.pending_event() == nullptr);
    CHECK(loc.parallel_pair_reason() == ParallelPairReason::parallel2_jump);
    REQUIRE(loc.pending_parallel_event() != nullptr);
    CHECK(std::string(loc.pending_parallel_event()) == "ODO:SINGLE:PARALLEL2_JUMP");
    CHECK(loc.pose().x_in == doctest::Approx(0.4));
    LocalizationInputs both = at(0.6, 0.0);
    both.parallel_valid = false;
    loc.update(both);
    CHECK(loc.degraded());
    REQUIRE(loc.pending_event() != nullptr);
    CHECK(std::string(loc.pending_event()) == "ODO:FALLBACK:PARALLEL_INVALID");
    loc.request_reset(Pose{});
    CHECK(loc.pending_parallel_event() == nullptr);
}

TEST_CASE(
    "Localization: zweites Parallelrad den ganzen Lauf getrennt -> nach der Wartezeit Start mit Rad 1, kein Rückfall") {
    const LocalizationConfig c = loc_config(true);
    Localization loc(c);
    loc.request_reset(Pose{0.0, 0.0, 90.0});
    LocalizationInputs in = at(0.0, 0.0);
    in.parallel2_valid = false;
    in.parallel2_in = nan_v;
    for (int i = 0; i < c.reset_wait_cycles; ++i)
        loc.update(in);
    REQUIRE(loc.started());
    CHECK_FALSE(loc.degraded());
    REQUIRE(loc.pending_parallel_event() != nullptr);
    CHECK(std::string(loc.pending_parallel_event()) == "ODO:SINGLE:PARALLEL2_INVALID");
    for (int i = 1; i <= 10; ++i) {
        LocalizationInputs s = at(0.2 * i, 0.0);
        s.parallel2_valid = false;
        loc.update(s);
    }
    CHECK_FALSE(loc.degraded());
    CHECK(loc.pose().y_in == doctest::Approx(2.0));
}

TEST_CASE("Fake-HAL: zweites Parallelrad (Vorzeichen, complete), Token in einer angenommenen Logzeile") {
    FakeMotor left, right;
    FakeRotation par, perp, par2;
    FakeImu imu;
    LocalizationDevices dev{&left, &right, &par, &perp, &imu};
    const SensorSuite three{.imu_count = 1, .has_gps = false, .distance_count = 0, .parallel_count = 2};
    CHECK(dev.complete(SensorSuite{}));
    CHECK_FALSE(dev.complete(three));
    dev.parallel2 = &par2;
    CHECK(dev.complete(three));
    LocalizationConfig c = loc_config(true);
    par2.pos_deg = 360.0;
    CHECK(read_localization_inputs(dev, c.scale).parallel2_in == doctest::Approx(pi * 2.0));
    c.scale.parallel2_sign = -1;
    CHECK(read_localization_inputs(dev, c.scale).parallel2_in == doctest::Approx(-pi * 2.0));
    c.scale.parallel2_sign = 1;

    Localization loc(c);
    loc.request_reset(Pose{});
    loc.update(read_localization_inputs(dev, c.scale));
    REQUIRE(loc.started());
    par2.is_connected = false;
    loc.update(read_localization_inputs(dev, c.scale));
    FakeLog log;
    LogRecord row;
    CHECK(record_with_localization(log, row, loc));
    CHECK(std::string(log.last.event) == "ODO:SINGLE:PARALLEL2_INVALID");
    LogRecord next;
    CHECK(record_with_localization(log, next, loc));
    CHECK(std::string(log.last.event).empty());
}
