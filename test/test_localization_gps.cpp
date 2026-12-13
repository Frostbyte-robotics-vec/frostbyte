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

// D-20: GPS-Fusion in der Lokalisierung (Einbaulage, Annahme/Ablehnung, Log-Token). Alle Zahlen sind Testwerte, bewusst
// nicht aus config/ (dort stehen Startwerte bzw. TODO(HW)).
using namespace frostbyte;
using namespace frostbyte::test;

namespace {

constexpr double nan_v = std::numeric_limits<double>::quiet_NaN();
constexpr GpsFusionParams fusion_params{.max_error_in = 3.0,
                                        .max_speed_in_s = 20.0,
                                        .gate_in = 15.0,
                                        .position_gain = 0.1,
                                        .heading_gain = 0.0,
                                        .resync_samples = 1000};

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
    c.odometry.still_cycles = 1000;  // Stillstand-Erkennung hier aus dem Spiel nehmen
    c.reset_wait_cycles = 50;
    c.cycle_s = 0.01;
    return c;
}

LocalizationConfig gps_config() {
    LocalizationConfig c = base_config();
    c.gps = GpsConfig{.enabled = true,
                      .mount = GpsMount{.x_in = 5.0, .y_in = 3.0, .heading_offset_deg = -90.0},
                      .fusion = fusion_params};
    return c;
}

// Odometrie: Roboter steht (alle Wege 0, Heading 0). gps: Messung am Drehmittelpunkt (schon umgerechnet).
LocalizationInputs standing(double gps_x_in, double gps_y_in, bool gps_valid = true) {
    LocalizationInputs in;
    in.gps = GpsReading{.valid = gps_valid, .x_in = gps_x_in, .y_in = gps_y_in, .heading_deg = 0.0, .error_in = 1.0};
    return in;
}

}  // namespace

TEST_CASE("Localization ohne GPS: GPS-Messungen in den Rohwerten ändern nichts, kein Token, keine GPS-Spalten") {
    Localization with_reading(base_config());
    Localization without(base_config());
    REQUIRE(with_reading.ready());
    with_reading.reset(Pose{}, standing(0.0, 0.0));
    without.reset(Pose{}, standing(0.0, 0.0, false));
    for (int i = 0; i < 50; ++i) {
        with_reading.update(standing(10.0, 0.0));
        without.update(standing(0.0, 0.0, false));
    }
    CHECK(with_reading.pose().x_in == without.pose().x_in);
    CHECK(with_reading.pose().y_in == without.pose().y_in);
    CHECK(with_reading.pending_gps_event() == nullptr);
    FakeLog log;
    LogRecord rec;
    CHECK(record_with_localization(log, rec, with_reading));
    CHECK(std::isnan(log.last.gx_in));
    CHECK(std::string(log.last.event).empty());
}

TEST_CASE("GpsConfig: ohne GPS stören nicht gemessene Einbauwerte nicht, mit GPS schon") {
    LocalizationConfig off = base_config();
    off.gps.mount = GpsMount{nan_v, nan_v, nan_v};
    CHECK(Localization(off).ready());

    LocalizationConfig on = gps_config();
    on.gps.mount.y_in = nan_v;
    CHECK_FALSE(Localization(on).ready());
    LocalizationConfig gate = gps_config();
    gate.gps.fusion.gate_in = 0.0;
    CHECK_FALSE(Localization(gate).ready());
    LocalizationConfig gain = gps_config();
    gain.gps.fusion.position_gain = 1.5;
    CHECK_FALSE(Localization(gain).ready());
    LocalizationConfig cyc = base_config();
    cyc.cycle_s = 0.0;
    CHECK_FALSE(Localization(cyc).ready());
}

TEST_CASE("Localization mit GPS: gute Messung zieht die Pose, Odometrie bleibt unberührt") {
    Localization loc(gps_config());
    REQUIRE(loc.ready());
    // GPS ist keine Pflichtquelle: Reset gelingt auch ohne Messung.
    REQUIRE(loc.reset(Pose{}, standing(0.0, 0.0, false)));
    CHECK(loc.pose().x_in == 0.0);
    for (int i = 0; i < 100; ++i)
        loc.update(standing(4.0, -2.0));  // Odometrie sagt: steht bei (0, 0); GPS sagt (4, -2)
    CHECK(loc.pose().x_in == doctest::Approx(4.0 * (1.0 - std::pow(0.9, 100))));
    CHECK(loc.pose().y_in == doctest::Approx(-2.0 * (1.0 - std::pow(0.9, 100))));
    CHECK(loc.odometry_pose().x_in == 0.0);
    CHECK(loc.gps_result() == GpsResult::accepted);
    REQUIRE(loc.pending_gps_event() != nullptr);
    CHECK(std::string(loc.pending_gps_event()) == "GPS:ACCEPTED");
}

TEST_CASE("Localization mit GPS: Ausreißer und zu schnelle Fahrt werden abgelehnt, Token je Wechsel") {
    Localization loc(gps_config());
    REQUIRE(loc.reset(Pose{}, standing(0.0, 0.0, false)));
    loc.update(standing(40.0, 0.0));  // 40 in > Tor 15 in
    CHECK(loc.gps_result() == GpsResult::outlier);
    CHECK(loc.pose().x_in == 0.0);
    CHECK(std::string(loc.pending_gps_event()) == "GPS:OUTLIER");
    loc.clear_event();

    // Gleiches Ergebnis noch einmal und Takte ohne Messung: kein neues Token.
    loc.update(standing(40.0, 0.0));
    loc.update(standing(0.0, 0.0, false));
    CHECK(loc.gps_result() == GpsResult::no_data);
    loc.update(standing(40.0, 0.0));
    CHECK(loc.pending_gps_event() == nullptr);

    // Zu schnell: Odometrie fährt 0,3 in je 10 ms = 30 in/s > 20 in/s. Gute Messung genau auf der Odometrie-Pose.
    LocalizationInputs fast = standing(0.3, 0.0);
    fast.left_in = fast.right_in = fast.parallel_in = 0.3;
    loc.update(fast);
    CHECK(loc.gps_result() == GpsResult::too_fast);
    CHECK(std::string(loc.pending_gps_event()) == "GPS:TOO_FAST");
    loc.clear_event();

    // Schlechte Güte
    LocalizationInputs bad = standing(0.3, 0.0);
    bad.left_in = bad.right_in = bad.parallel_in = 0.3;
    bad.gps.error_in = 5.0;
    loc.update(bad);
    CHECK(loc.gps_result() == GpsResult::bad_quality);
    CHECK(std::string(loc.pending_gps_event()) == "GPS:BAD_QUALITY");
}

TEST_CASE("Fake-HAL: GPS-Sensor abseits der Mitte, Roboter dreht auf der Stelle -> korrigierte Position bleibt fest") {
    FakeMotor left, right;
    FakeRotation par, perp;
    FakeImu imu;
    FakeGps gps;
    const LocalizationConfig c = gps_config();
    const LocalizationDevices dev{&left, &right, &par, &perp, &imu, &gps};
    REQUIRE(dev.complete(true));
    const GpsMount m = c.gps.mount;
    const TrackingGeometry g = c.odometry.geometry;
    const double track_in = c.odometry.drive.track_width_in;
    const double track_deg_per_in = 360.0 / (pi * c.scale.tracking_wheel_diameter_in);
    const double drive_deg_per_in = 360.0 / (pi * c.scale.drive_wheel_diameter_in * c.scale.drive_wheel_per_motor_rev);
    const double cx = 20.0, cy = -30.0;

    Localization loc(c);
    loc.request_reset(Pose{cx, cy, 0.0});
    double max_dev_in = 0.0;
    for (int i = 0; i <= 180; ++i) {
        const double h_deg = static_cast<double>(i);
        const double th = deg_to_rad(h_deg);
        left.pos_deg = -th * track_in / 2.0 * drive_deg_per_in;
        right.pos_deg = th * track_in / 2.0 * drive_deg_per_in;
        par.pos_deg = -th * g.parallel_y_in * track_deg_per_in;
        perp.pos_deg = th * g.perpendicular_x_in * track_deg_per_in;
        imu.deg = wrap_deg(h_deg);
        // Sensor misst seine eigene Lage: Mittelpunkt plus gedrehter Versatz, Heading plus Einbauwinkel.
        gps.reading = hal::GpsReading{.valid = true,
                                      .x_in = cx + std::cos(th) * m.x_in - std::sin(th) * m.y_in,
                                      .y_in = cy + std::sin(th) * m.x_in + std::cos(th) * m.y_in,
                                      .heading_deg = wrap_deg(h_deg + m.heading_offset_deg),
                                      .error_in = 1.0};
        loc.update(read_localization_inputs(dev, c.scale, c.gps.mount));
        max_dev_in = std::max(max_dev_in, std::hypot(loc.pose().x_in - cx, loc.pose().y_in - cy));
    }
    REQUIRE(loc.started());
    CHECK(loc.gps_result() == GpsResult::accepted);
    CHECK(max_dev_in < 1e-6);
    CHECK(loc.last_gps().x_in == doctest::Approx(cx));
    CHECK(loc.pose().heading_deg == doctest::Approx(180.0));

    // Gegenprobe: ohne Einbaulage zöge die Fusion die Pose vom Mittelpunkt weg (der Test prüft also etwas).
    Localization naive(c);
    naive.request_reset(Pose{cx, cy, 0.0});
    left.pos_deg = right.pos_deg = par.pos_deg = perp.pos_deg = imu.deg = 0.0;
    gps.reading =
        hal::GpsReading{.valid = true, .x_in = cx + m.x_in, .y_in = cy + m.y_in, .heading_deg = 0.0, .error_in = 1.0};
    for (int i = 0; i < 50; ++i)
        naive.update(read_localization_inputs(dev, c.scale, GpsMount{}));
    CHECK(std::hypot(naive.pose().x_in - cx, naive.pose().y_in - cy) > 1.0);
}

TEST_CASE(
    "Fake-HAL: GPS-Ausreißer und Messung bei zu schneller Fahrt werden abgelehnt, Pose bleibt bei der Odometrie") {
    FakeMotor left, right;
    FakeRotation par, perp;
    FakeImu imu;
    FakeGps gps;
    const LocalizationConfig c = gps_config();
    const LocalizationDevices dev{&left, &right, &par, &perp, &imu, &gps};
    const GpsMount m = c.gps.mount;
    const double track_deg_per_in = 360.0 / (pi * c.scale.tracking_wheel_diameter_in);
    const double drive_deg_per_in = 360.0 / (pi * c.scale.drive_wheel_diameter_in * c.scale.drive_wheel_per_motor_rev);
    // Sensorlage bei Roboterpose (x, 0, 0°): Mittelpunkt plus Versatz, Heading plus Einbauwinkel.
    auto sensor_at = [&](double x_in) {
        return hal::GpsReading{
            .valid = true, .x_in = x_in + m.x_in, .y_in = m.y_in, .heading_deg = m.heading_offset_deg, .error_in = 1.0};
    };
    auto drive_to = [&](double x_in) {
        left.pos_deg = right.pos_deg = x_in * drive_deg_per_in;
        par.pos_deg = x_in * track_deg_per_in;
    };

    Localization loc(c);
    loc.request_reset(Pose{});
    drive_to(0.0);
    gps.reading = sensor_at(30.0);  // 30 in daneben, Tor 15 in
    for (int i = 0; i < 5; ++i)
        loc.update(read_localization_inputs(dev, c.scale, m));
    REQUIRE(loc.started());
    CHECK(loc.gps_result() == GpsResult::outlier);
    CHECK(loc.pose().x_in == 0.0);
    CHECK(std::string(loc.pending_gps_event()) == "GPS:OUTLIER");

    // 0,25 in je 10 ms = 25 in/s > 20 in/s; GPS zeigt 3 in voraus (innerhalb des Tors), wird trotzdem nicht genommen.
    double x = 0.0;
    for (int i = 0; i < 20; ++i) {
        x += 0.25;
        drive_to(x);
        gps.reading = sensor_at(x + 3.0);
        loc.update(read_localization_inputs(dev, c.scale, m));
    }
    CHECK(loc.gps_result() == GpsResult::too_fast);
    CHECK(loc.pose().x_in == doctest::Approx(x));
    CHECK(std::string(loc.pending_gps_event()) == "GPS:TOO_FAST");
}

TEST_CASE("record_with_localization mit GPS: GPS-Spalten (Mittelpunkt) und beide Token, gelöscht erst nach Annahme") {
    Localization loc(gps_config());
    REQUIRE(loc.reset(Pose{}, standing(0.0, 0.0, false)));
    LocalizationInputs in = standing(2.0, 1.0);
    in.imu_valid = false;  // zugleich Rückfall der Odometrie
    loc.update(in);
    REQUIRE(loc.pending_event() != nullptr);
    REQUIRE(loc.pending_gps_event() != nullptr);

    FakeLog log;
    log.accept = false;
    LogRecord rec;
    LogRecord::set_text(rec.event, "PHASE:AUTONOMOUS");
    CHECK_FALSE(record_with_localization(log, rec, loc));
    CHECK(std::string(log.last.event) == "PHASE:AUTONOMOUS;ODO:FALLBACK:IMU;GPS:ACCEPTED");
    CHECK(log.last.gx_in == doctest::Approx(2.0));
    CHECK(log.last.gy_in == doctest::Approx(1.0));
    CHECK(log.last.g_err_in == doctest::Approx(1.0));
    CHECK(loc.pending_gps_event() != nullptr);

    log.accept = true;
    LogRecord next;
    CHECK(record_with_localization(log, next, loc));
    CHECK(loc.pending_event() == nullptr);
    CHECK(loc.pending_gps_event() == nullptr);

    // Takt ohne Messung: GPS-Spalten leer.
    loc.update(standing(0.0, 0.0, false));
    LogRecord empty;
    CHECK(record_with_localization(log, empty, loc));
    CHECK(std::isnan(log.last.gx_in));
}

TEST_CASE("Längste Token-Kombination passt in die Spalte event") {
    LogRecord rec;
    LogRecord::set_text(rec.event, "PHASE:AUTONOMOUS");
    LogRecord::append_event(rec.event, "ODO:FALLBACK:PERPENDICULAR_INVALID");
    LogRecord::append_event(rec.event, "GPS:BAD_QUALITY");
    CHECK(std::string(rec.event) == "PHASE:AUTONOMOUS;ODO:FALLBACK:PERPENDICULAR_INVALID;GPS:BAD_QUALITY");
}

TEST_CASE("Neuer Lauf: Fusion und offenes GPS-Token werden verworfen, Pose = Startpose") {
    Localization loc(gps_config());
    REQUIRE(loc.reset(Pose{}, standing(0.0, 0.0, false)));
    for (int i = 0; i < 30; ++i)
        loc.update(standing(4.0, 0.0));
    REQUIRE(loc.pose().x_in > 1.0);
    loc.request_reset(Pose{-10.0, 5.0, 45.0});
    CHECK(loc.pending_gps_event() == nullptr);
    loc.update(standing(0.0, 0.0, false));
    REQUIRE(loc.started());
    CHECK(loc.pose().x_in == doctest::Approx(-10.0));
    CHECK(loc.pose().y_in == doctest::Approx(5.0));
    CHECK(loc.pose().heading_deg == doctest::Approx(45.0));
    // Erste echte Messung im neuen Lauf erzeugt wieder ein Token (auch wenn es im alten Lauf dasselbe Ergebnis war).
    loc.update(standing(-10.0, 5.0));
    REQUIRE(loc.pending_gps_event() != nullptr);
    CHECK(std::string(loc.pending_gps_event()) == "GPS:ACCEPTED");
}

TEST_CASE("gps_token und GpsEventTracker") {
    CHECK(gps_token(GpsResult::no_data) == nullptr);
    CHECK(std::string(gps_token(GpsResult::accepted)) == "GPS:ACCEPTED");
    CHECK(std::string(gps_token(GpsResult::outlier)) == "GPS:OUTLIER");
    CHECK(std::string(gps_token(GpsResult::too_fast)) == "GPS:TOO_FAST");
    CHECK(std::string(gps_token(GpsResult::bad_quality)) == "GPS:BAD_QUALITY");
    GpsEventTracker t;
    t.observe(GpsResult::no_data);
    CHECK(t.pending() == nullptr);
    t.observe(GpsResult::accepted);
    t.observe(GpsResult::no_data);
    t.observe(GpsResult::outlier);  // offen ist der Stand seit der letzten aufgezeichneten Zeile
    CHECK(std::string(t.pending()) == "GPS:OUTLIER");
    t.observe(GpsResult::accepted);
    t.observe(GpsResult::outlier);  // hin und zurück vor der nächsten Zeile: weiter OUTLIER, kein doppeltes Token
    CHECK(std::string(t.pending()) == "GPS:OUTLIER");
    t.clear();
    t.observe(GpsResult::outlier);
    CHECK(t.pending() == nullptr);
    t.observe(GpsResult::accepted);
    t.observe(GpsResult::outlier);  // zwischen zwei Zeilen weg und zurück: nichts zu melden
    CHECK(t.pending() == nullptr);
    t.reset();
    t.observe(GpsResult::outlier);
    CHECK(std::string(t.pending()) == "GPS:OUTLIER");
}

TEST_CASE("config: GPS-Block je Roboter folgt sensors.has_gps") {
    CHECK(config::robot_a::localization.gps.enabled == config::robot_a::sensors.has_gps);
    CHECK(config::robot_b::localization.gps.enabled == config::robot_b::sensors.has_gps);
}
