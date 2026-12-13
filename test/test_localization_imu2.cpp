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

// D-19: Localization mit zweiter IMU (ImuPair davor). Alle Zahlen sind Testwerte, nicht aus config/.
using namespace frostbyte;
using namespace frostbyte::test;

namespace {

constexpr double nan_v = std::numeric_limits<double>::quiet_NaN();

LocalizationConfig loc_config(bool two_imus) {
    LocalizationConfig c;
    c.scale = SensorScale{.tracking_wheel_diameter_in = 2.0,
                          .drive_wheel_diameter_in = 3.0,
                          .drive_wheel_per_motor_rev = 0.5,
                          .parallel_sign = 1,
                          .perpendicular_sign = 1,
                          .imu_sign = 1,
                          .imu2_sign = 1};
    c.odometry.geometry = TrackingGeometry{2.5, -3.0};
    c.odometry.drive = DriveOdometryParams{12.0, 3.0, 0.05, 0.2, 20};
    c.odometry.jump_in = 1.0;
    c.odometry.still_wheel_in = 0.01;
    c.odometry.still_drive_in = 0.1;
    c.odometry.still_cycles = 10;
    c.reset_wait_cycles = 50;
    c.cycle_s = 0.01;
    c.imu2 = ImuPairConfig{.enabled = two_imus, .disagree_deg = 4.0};
    return c;
}

// Geradeausfahrt; IMU 1 und IMU 2 mit eigenem Einbau-Nullpunkt.
LocalizationInputs straight(double total_in, double h1 = 0.0, double h2 = 50.0) {
    LocalizationInputs in;
    in.left_in = in.right_in = total_in;
    in.parallel_in = total_in;
    in.imu_heading_deg = h1;
    in.imu2_heading_deg = h2;
    return in;
}

}  // namespace

TEST_CASE("sensors_supported: 1 oder 2 IMUs, nicht 0 oder 3") {
    CHECK(sensors_supported(SensorSuite{.imu_count = 1}));
    CHECK(sensors_supported(SensorSuite{.imu_count = 2}));
    CHECK_FALSE(sensors_supported(SensorSuite{.imu_count = 0}));
    CHECK_FALSE(sensors_supported(SensorSuite{.imu_count = 3}));
    CHECK(sensors_supported(SensorSuite{.imu_count = 2, .distance_count = 4}));  // D-21: bis 4 Distanzsensoren
    CHECK_FALSE(sensors_supported(SensorSuite{.imu_count = 2, .distance_count = 5}));
}

TEST_CASE("config: zweite IMU wird nur mit imu_count = 2 geprüft") {
    LocalizationConfig one = loc_config(false);
    one.scale.imu2_sign = 0;  // nicht gemessen, stört ohne zweite IMU nicht
    one.imu2.disagree_deg = nan_v;
    CHECK(Localization(one).ready());
    LocalizationConfig two = loc_config(true);
    CHECK(Localization(two).ready());
    two.scale.imu2_sign = 0;
    CHECK_FALSE(Localization(two).ready());
    two = loc_config(true);
    two.imu2.disagree_deg = 0.0;
    CHECK_FALSE(Localization(two).ready());
    two.imu2.disagree_deg = nan_v;
    CHECK_FALSE(Localization(two).ready());
    // Beide Roboter: eine IMU, imu2.enabled folgt sensors.imu_count
    CHECK(config::robot_a::localization.imu2.enabled == (config::robot_a::sensors.imu_count == 2));
    CHECK(config::robot_b::localization.imu2.enabled == (config::robot_b::sensors.imu_count == 2));
}

TEST_CASE("Localization mit einer IMU: Werte der zweiten IMU werden nicht angesehen") {
    Localization a(loc_config(false));
    Localization b(loc_config(false));
    a.reset(Pose{}, straight(0.0, 10.0));
    LocalizationInputs junk = straight(0.0, 10.0, nan_v);
    junk.imu2_valid = false;
    b.reset(Pose{}, junk);  // gelingt trotz ungültiger zweiter IMU
    REQUIRE(b.started());
    for (int i = 1; i <= 50; ++i) {
        a.update(straight(0.1 * i, 10.0 + 0.2 * i));
        LocalizationInputs in = straight(0.1 * i, 10.0 + 0.2 * i, 99.0 * i);
        in.imu2_valid = (i % 2) == 0;
        b.update(in);
    }
    CHECK(a.pose().x_in == b.pose().x_in);  // bit-gleich
    CHECK(a.pose().y_in == b.pose().y_in);
    CHECK(a.pose().heading_deg == b.pose().heading_deg);
    CHECK(b.pending_imu_event() == nullptr);
    CHECK(b.imu_pair_reason() == ImuPairReason::none);
}

TEST_CASE("Localization mit zwei IMUs: Heading = Mittelwert, Einbau-Nullpunkte fallen heraus") {
    Localization loc(loc_config(true));
    REQUIRE(loc.reset(Pose{0.0, 0.0, 90.0}, straight(0.0, 0.0, 50.0)));
    LocalizationInputs in = straight(0.0, 1.0, 50.0);  // IMU 1 misst 1° zu viel
    loc.update(in);
    CHECK(loc.pose().heading_deg == doctest::Approx(90.5));
    CHECK_FALSE(loc.degraded());
    CHECK(loc.pending_imu_event() == nullptr);
}

TEST_CASE("Localization: Reset wartet auch auf die zweite IMU") {
    Localization loc(loc_config(true));
    LocalizationInputs in = straight(0.0);
    in.imu2_valid = false;
    CHECK_FALSE(loc.reset(Pose{}, in));
    CHECK_FALSE(loc.started());
}

TEST_CASE("Localization: zweite IMU springt -> nur IMU:SINGLE, kein Rückfall der Odometrie") {
    Localization loc(loc_config(true));
    loc.reset(Pose{}, straight(0.0));
    loc.update(straight(0.1));
    LocalizationInputs bad = straight(0.2);
    bad.imu2_heading_deg += 30.0;
    loc.update(bad);
    CHECK_FALSE(loc.degraded());
    CHECK(loc.pending_event() == nullptr);
    CHECK(loc.imu_pair_reason() == ImuPairReason::imu2_jump);
    REQUIRE(loc.pending_imu_event() != nullptr);
    CHECK(std::string(loc.pending_imu_event()) == "IMU:SINGLE:IMU2_JUMP");
    CHECK(loc.pose().heading_deg == doctest::Approx(0.0));
    // Weiter mit IMU 1, die zweite darf machen, was sie will
    for (int i = 3; i <= 30; ++i) {
        LocalizationInputs in = straight(0.1 * i);
        in.imu2_heading_deg = 77.0 * i;
        loc.update(in);
    }
    CHECK_FALSE(loc.degraded());
    CHECK(loc.pose().x_in == doctest::Approx(3.0));
    CHECK(loc.pose().heading_deg == doctest::Approx(0.0));
    // neuer Lauf: Token und Grund weg
    loc.request_reset(Pose{});
    CHECK(loc.pending_imu_event() == nullptr);
    loc.update(straight(3.0));
    CHECK(loc.started());
    CHECK(loc.imu_pair_reason() == ImuPairReason::none);
}

TEST_CASE("Localization: beide IMUs fallen aus -> ODO:FALLBACK:IMU (darunter)") {
    {
        Localization loc(loc_config(true));
        loc.reset(Pose{}, straight(0.0));
        LocalizationInputs in = straight(0.1);
        in.imu_valid = in.imu2_valid = false;
        loc.update(in);
        CHECK(loc.degraded());
        CHECK(loc.fallback_reason() == TrackedFallbackReason::imu);
        CHECK(loc.pending_imu_event() == nullptr);  // gleichzeitig: nur das Token der Odometrie
    }
    {
        Localization loc(loc_config(true));
        loc.reset(Pose{}, straight(0.0));
        LocalizationInputs in = straight(0.1);
        in.imu_valid = false;
        loc.update(in);
        CHECK_FALSE(loc.degraded());
        REQUIRE(loc.pending_imu_event() != nullptr);
        CHECK(std::string(loc.pending_imu_event()) == "IMU:SINGLE:IMU1_INVALID");
        in = straight(0.2);
        in.imu_valid = in.imu2_valid = false;
        loc.update(in);
        CHECK(loc.degraded());
        REQUIRE(loc.pending_event() != nullptr);
        CHECK(std::string(loc.pending_event()) == "ODO:FALLBACK:IMU");
    }
}

TEST_CASE("Localization: zweite IMU den ganzen Lauf getrennt -> nach der Wartezeit Start mit IMU 1, kein Rückfall") {
    const LocalizationConfig c = loc_config(true);
    Localization loc(c);
    loc.request_reset(Pose{0.0, 0.0, 90.0});
    LocalizationInputs in = straight(0.0);
    in.imu2_valid = false;
    in.imu2_heading_deg = nan_v;
    for (int i = 0; i < c.reset_wait_cycles; ++i)
        loc.update(in);
    REQUIRE(loc.started());
    CHECK_FALSE(loc.degraded());
    REQUIRE(loc.pending_imu_event() != nullptr);
    CHECK(std::string(loc.pending_imu_event()) == "IMU:SINGLE:IMU2_INVALID");
    for (int i = 1; i <= 10; ++i) {
        LocalizationInputs step = in;
        step.left_in = step.right_in = step.parallel_in = 0.2 * i;
        loc.update(step);
    }
    CHECK_FALSE(loc.degraded());
    CHECK(loc.pose().y_in == doctest::Approx(2.0));
}

TEST_CASE("Fake-HAL bis Logzeile: Kabel der zweiten IMU gezogen -> IMU:SINGLE in genau einer angenommenen Zeile") {
    FakeMotor left, right;
    FakeRotation par, perp;
    FakeImu imu, imu2;
    LocalizationDevices dev{&left, &right, &par, &perp, &imu};
    CHECK(dev.complete());
    CHECK_FALSE(dev.complete(false, true));
    dev.imu2 = &imu2;
    CHECK(dev.complete(false, true));
    const LocalizationConfig c = loc_config(true);
    imu2.deg = 40.0;
    LocalizationInputs in = read_localization_inputs(dev, c.scale);
    CHECK(in.imu2_valid);
    CHECK(in.imu2_heading_deg == doctest::Approx(40.0));

    Localization loc(c);
    loc.request_reset(Pose{});
    loc.update(read_localization_inputs(dev, c.scale));
    REQUIRE(loc.started());
    imu2.is_connected = false;
    loc.update(read_localization_inputs(dev, c.scale));
    FakeLog log;
    log.accept = false;
    LogRecord dropped;
    CHECK_FALSE(record_with_localization(log, dropped, loc));
    CHECK(std::string(log.last.event) == "IMU:SINGLE:IMU2_INVALID");
    log.accept = true;
    LogRecord row;
    CHECK(record_with_localization(log, row, loc));
    CHECK(std::string(log.last.event) == "IMU:SINGLE:IMU2_INVALID");
    LogRecord later;
    CHECK(record_with_localization(log, later, loc));
    CHECK(std::string(log.last.event).empty());
    // Vorzeichen der zweiten IMU aus der Skala
    LocalizationConfig neg = c;
    neg.scale.imu2_sign = -1;
    imu2.is_connected = true;
    CHECK(read_localization_inputs(dev, neg.scale).imu2_heading_deg == doctest::Approx(-40.0));
}
