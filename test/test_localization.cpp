#include <cmath>
#include <cstring>
#include <limits>
#include <string>

#include "config/runner.hpp"
#include "config/stacker.hpp"
#include "core/logger.hpp"
#include "core/units.hpp"
#include "doctest/doctest.h"
#include "estimation/localization.hpp"

// D-18: Localization (Pose aus FallbackOdometry), Umrechnung der HAL-Rohwerte, Rückfall-Token fürs Log.
// Alle Zahlen sind Testwerte, bewusst nicht aus config/ (dort stehen Schätzungen bzw. TODO(HW)).
using namespace frostbyte;

namespace {

constexpr double nan_v = std::numeric_limits<double>::quiet_NaN();

class FakeMotor : public hal::Motor {
public:
    void set_voltage_v(double) override {}
    void stop() override {}
    double position_deg() const override { return pos_deg; }
    double velocity_deg_s() const override { return 0.0; }
    double temperature_c() const override { return 30.0; }
    double current_a() const override { return 0.0; }
    bool connected() const override { return is_connected; }
    double pos_deg = 0.0;
    bool is_connected = true;
};

class FakeRotation : public hal::RotationSensor {
public:
    double position_deg() const override { return pos_deg; }
    double velocity_deg_s() const override { return 0.0; }
    void reset() override { pos_deg = 0.0; }
    bool connected() const override { return is_connected; }
    double pos_deg = 0.0;
    bool is_connected = true;
};

class FakeImu : public hal::Imu {
public:
    double heading_deg() const override { return deg; }
    bool calibrating() const override { return is_calibrating; }
    bool connected() const override { return is_connected; }
    double deg = 0.0;
    bool is_calibrating = false;
    bool is_connected = true;
};

SensorScale test_scale() {
    SensorScale s;
    s.tracking_wheel_diameter_in = 2.0;
    s.drive_wheel_diameter_in = 3.0;
    s.drive_wheel_per_motor_rev = 0.5;
    s.parallel_sign = 1;
    s.perpendicular_sign = 1;
    s.imu_sign = 1;
    return s;
}

LocalizationConfig test_config() {
    LocalizationConfig c;
    c.scale = test_scale();
    c.odometry.geometry = TrackingGeometry{2.5, -3.0};
    c.odometry.drive = DriveOdometryParams{12.0, 3.0, 0.05, 0.2, 20};
    c.odometry.jump_in = 1.0;
    c.odometry.still_wheel_in = 0.01;
    c.odometry.still_drive_in = 0.1;
    c.odometry.still_cycles = 10;
    c.reset_wait_cycles = 50;
    return c;
}

LocalizationInputs straight(double total_in, double heading_deg = 0.0) {
    LocalizationInputs in;
    in.left_in = in.right_in = total_in;
    in.parallel_in = total_in;
    in.perpendicular_in = 0.0;
    in.imu_heading_deg = heading_deg;
    return in;
}

}  // namespace

TEST_CASE("read_localization_inputs: Grad werden zu Zoll, Vorzeichen aus der Skala") {
    FakeMotor left, right;
    FakeRotation par, perp;
    FakeImu imu;
    const LocalizationDevices dev{&left, &right, &par, &perp, &imu};
    SensorScale s = test_scale();

    par.pos_deg = 360.0;    // eine Umdrehung Tracking-Rad, 2 in Durchmesser
    perp.pos_deg = -180.0;  // halbe Umdrehung rückwärts
    left.pos_deg = 720.0;   // zwei Motorumdrehungen = eine Radumdrehung (0,5), 3 in Durchmesser
    right.pos_deg = 360.0;
    imu.deg = 30.0;

    LocalizationInputs in = read_localization_inputs(dev, s);
    CHECK(in.parallel_in == doctest::Approx(pi * 2.0));
    CHECK(in.perpendicular_in == doctest::Approx(-pi));
    CHECK(in.left_in == doctest::Approx(pi * 3.0));
    CHECK(in.right_in == doctest::Approx(pi * 1.5));
    CHECK(in.imu_heading_deg == doctest::Approx(30.0));
    CHECK(in.parallel_valid);
    CHECK(in.perpendicular_valid);
    CHECK(in.drive_valid);
    CHECK(in.imu_valid);

    s.parallel_sign = -1;
    s.perpendicular_sign = -1;
    s.imu_sign = -1;
    in = read_localization_inputs(dev, s);
    CHECK(in.parallel_in == doctest::Approx(-pi * 2.0));
    CHECK(in.perpendicular_in == doctest::Approx(pi));
    CHECK(in.imu_heading_deg == doctest::Approx(-30.0));
}

TEST_CASE("read_localization_inputs: kalibrierende oder fehlende Geräte sind ungültig") {
    FakeMotor left, right;
    FakeRotation par, perp;
    FakeImu imu;
    const LocalizationDevices dev{&left, &right, &par, &perp, &imu};

    imu.is_calibrating = true;
    CHECK_FALSE(read_localization_inputs(dev, test_scale()).imu_valid);
    imu.is_calibrating = false;
    imu.is_connected = false;
    CHECK_FALSE(read_localization_inputs(dev, test_scale()).imu_valid);
    imu.is_connected = true;

    par.is_connected = false;
    CHECK_FALSE(read_localization_inputs(dev, test_scale()).parallel_valid);
    perp.is_connected = false;
    CHECK_FALSE(read_localization_inputs(dev, test_scale()).perpendicular_valid);
    right.is_connected = false;
    CHECK_FALSE(read_localization_inputs(dev, test_scale()).drive_valid);

    // Ohne Geräte (Ports noch offen, D-13): alles ungültig, kein Absturz.
    CHECK_FALSE(LocalizationDevices{}.complete());
    CHECK(dev.complete());
    const LocalizationInputs none = read_localization_inputs(LocalizationDevices{}, test_scale());
    CHECK_FALSE(none.drive_valid);
    CHECK_FALSE(none.parallel_valid);
    CHECK_FALSE(none.perpendicular_valid);
    CHECK_FALSE(none.imu_valid);
}

TEST_CASE("Localization: geradeaus und Drehung auf der Stelle") {
    Localization loc(test_config());
    REQUIRE(loc.ready());
    CHECK_FALSE(loc.started());
    loc.reset(Pose{10.0, -5.0, 90.0}, straight(0.0, 40.0));  // IMU-Versatz 40° zum Feld fällt heraus
    CHECK(loc.started());
    for (int i = 1; i <= 100; ++i)
        loc.update(straight(0.24 * i, 40.0));  // 24 in in Richtung 90°
    CHECK(loc.pose().x_in == doctest::Approx(10.0).epsilon(1e-9));
    CHECK(loc.pose().y_in == doctest::Approx(19.0));
    CHECK(loc.pose().heading_deg == doctest::Approx(90.0));
    CHECK_FALSE(loc.degraded());
    CHECK(loc.pending_event() == nullptr);

    // Drehung auf der Stelle um 90° nach links: Räder abseits der Mitte messen Bogenlänge mit.
    const TrackingGeometry g = test_config().odometry.geometry;
    const double track_in = test_config().odometry.drive.track_width_in;
    const double base = 24.0;
    for (int i = 1; i <= 90; ++i) {
        const double th = deg_to_rad(static_cast<double>(i));
        LocalizationInputs in;
        in.left_in = base - th * track_in / 2.0;
        in.right_in = base + th * track_in / 2.0;
        in.parallel_in = base - th * g.parallel_y_in;
        in.perpendicular_in = th * g.perpendicular_x_in;
        in.imu_heading_deg = 40.0 + i;
        loc.update(in);
    }
    CHECK(loc.pose().x_in == doctest::Approx(10.0).epsilon(1e-6));
    CHECK(loc.pose().y_in == doctest::Approx(19.0).epsilon(1e-6));
    CHECK(loc.pose().heading_deg == doctest::Approx(180.0));
    CHECK_FALSE(loc.degraded());
}

TEST_CASE("Localization: Rad springt -> Rückfall, genau ein Token, bleibt bis zur Bestätigung") {
    Localization loc(test_config());
    loc.reset(Pose{}, straight(0.0));
    loc.update(straight(0.1));
    LocalizationInputs bad = straight(0.2);
    bad.parallel_in += 5.0;  // Sprung über jump_in
    loc.update(bad);
    REQUIRE(loc.degraded());
    CHECK(loc.fallback_reason() == TrackedFallbackReason::parallel_jump);
    REQUIRE(loc.pending_event() != nullptr);
    CHECK(std::string(loc.pending_event()) == "ODO:FALLBACK:PARALLEL_JUMP");

    // Nicht bestätigt (z. B. kein Logtakt oder record() scheitert): das Token bleibt stehen.
    loc.update(straight(0.3));
    loc.update(straight(0.4));
    REQUIRE(loc.pending_event() != nullptr);
    CHECK(std::string(loc.pending_event()) == "ODO:FALLBACK:PARALLEL_JUMP");
    loc.clear_event();
    CHECK(loc.pending_event() == nullptr);
    // Weitere Takte im Rückfall erzeugen kein neues Token.
    for (int i = 5; i < 20; ++i)
        loc.update(straight(0.1 * i));
    CHECK(loc.pending_event() == nullptr);
    CHECK(loc.degraded());

    // reset (neues Match) hebt den Rückfall auf.
    loc.reset(Pose{}, straight(0.0));
    CHECK_FALSE(loc.degraded());
    CHECK(loc.pending_event() == nullptr);
}

TEST_CASE("Localization: ungültiges IMU bzw. Querrad -> Rückfall mit eigenem Token") {
    {
        Localization loc(test_config());
        loc.reset(Pose{}, straight(0.0));
        LocalizationInputs in = straight(0.1);
        in.perpendicular_valid = false;
        loc.update(in);
        REQUIRE(loc.pending_event() != nullptr);
        CHECK(std::string(loc.pending_event()) == "ODO:FALLBACK:PERPENDICULAR_INVALID");
    }
    {
        Localization loc(test_config());
        loc.reset(Pose{}, straight(0.0));
        LocalizationInputs in = straight(0.1);
        in.imu_valid = false;
        loc.update(in);
        REQUIRE(loc.pending_event() != nullptr);
        CHECK(std::string(loc.pending_event()) == "ODO:FALLBACK:IMU");
        CHECK(std::isfinite(loc.pose().x_in));
        CHECK(std::isfinite(loc.pose().heading_deg));
    }
}

TEST_CASE("Localization: ungültige Antriebsencoder halten den letzten Wert, keine NaN-Pose") {
    Localization loc(test_config());
    loc.reset(Pose{}, straight(0.0));
    for (int i = 1; i <= 10; ++i)
        loc.update(straight(0.1 * i));
    LocalizationInputs in = straight(1.1);
    in.drive_valid = false;
    in.left_in = in.right_in = nan_v;
    loc.update(in);
    CHECK(std::isfinite(loc.pose().x_in));
    CHECK(std::isfinite(loc.pose().y_in));
    CHECK(loc.pose().x_in == doctest::Approx(1.1));
}

TEST_CASE("Localization: update vor reset ändert nichts") {
    Localization loc(test_config());
    loc.update(straight(5.0));
    CHECK_FALSE(loc.started());
    CHECK(loc.pose().x_in == 0.0);
    CHECK(loc.pending_event() == nullptr);
}

TEST_CASE("Localization: nicht endliche Werte in config -> nicht bereit, rechnet nicht") {
    LocalizationConfig c = test_config();
    c.odometry.geometry.parallel_y_in = nan_v;
    Localization loc(c);
    CHECK_FALSE(loc.ready());
    loc.reset(Pose{1.0, 2.0, 3.0}, straight(0.0));
    loc.update(straight(5.0));
    CHECK_FALSE(loc.started());
    CHECK(std::isfinite(loc.pose().x_in));
    CHECK(loc.pose().x_in == 0.0);

    LocalizationConfig d = test_config();
    d.scale.drive_wheel_per_motor_rev = nan_v;
    CHECK_FALSE(Localization(d).ready());
    LocalizationConfig e = test_config();
    e.scale.parallel_sign = 0;
    CHECK_FALSE(Localization(e).ready());
    LocalizationConfig f = test_config();
    f.odometry.still_cycles = 0;
    CHECK_FALSE(Localization(f).ready());
    LocalizationConfig w = test_config();
    w.reset_wait_cycles = 0;
    CHECK_FALSE(Localization(w).ready());
}

TEST_CASE("fallback_token: jeder Grund hat ein eigenes Token mit Präfix ODO:FALLBACK:") {
    const TrackedFallbackReason all[] = {
        TrackedFallbackReason::parallel_invalid,
        TrackedFallbackReason::parallel_jump,
        TrackedFallbackReason::parallel_stall,
        TrackedFallbackReason::perpendicular_invalid,
        TrackedFallbackReason::perpendicular_jump,
        TrackedFallbackReason::perpendicular_stall,
        TrackedFallbackReason::imu,
    };
    CHECK(fallback_token(TrackedFallbackReason::none) == nullptr);
    for (std::size_t i = 0; i < sizeof all / sizeof all[0]; ++i) {
        const char* t = fallback_token(all[i]);
        REQUIRE(t != nullptr);
        CHECK(std::strncmp(t, "ODO:FALLBACK:", 13) == 0);
        CHECK(std::strlen("PHASE:AUTONOMOUS;") + std::strlen(t) < LogRecord::event_len);  // passt neben PHASE:…
        for (std::size_t j = 0; j < i; ++j)
            CHECK(std::string(t) != fallback_token(all[j]));
    }
}

TEST_CASE("LogRecord::append_event hängt mit ; an") {
    LogRecord r;
    LogRecord::append_event(r.event, "PHASE:AUTONOMOUS");
    CHECK(std::string(r.event) == "PHASE:AUTONOMOUS");
    LogRecord::append_event(r.event, "ODO:FALLBACK:IMU");
    CHECK(std::string(r.event) == "PHASE:AUTONOMOUS;ODO:FALLBACK:IMU");
    LogRecord::append_event(r.event, nullptr);
    CHECK(std::string(r.event) == "PHASE:AUTONOMOUS;ODO:FALLBACK:IMU");
}

TEST_CASE("config: Sensor-Ausstattung und Lokalisierung je Roboter") {
    // Heute umgesetzt: 2 Tracking-Räder, 1 IMU, ohne GPS und Distanz (D-19/D-20/D-21 erweitern das).
    CHECK(config::stacker::sensors.imu_count == 1);
    CHECK(config::runner::sensors.imu_count == 1);
    CHECK_FALSE(config::stacker::sensors.has_gps);
    CHECK_FALSE(config::runner::sensors.has_gps);
    CHECK(config::stacker::sensors.distance_count == 0);
    CHECK(config::runner::sensors.distance_count == 0);
    // Runner: Geometrie aus CAD-01 übernommen.
    CHECK(config::runner::localization.odometry.geometry.parallel_y_in ==
          config::runner::tracking_geometry.parallel_y_in);
    CHECK(config::runner::localization.scale.tracking_wheel_diameter_in == config::runner::tracking_wheel_diameter_in);
}

TEST_CASE("Localization: Reset-Wunsch wartet auf gültige Rohwerte (IMU kalibriert noch), danach kein Rückfall") {
    Localization loc(test_config());
    LocalizationInputs calibrating = straight(0.0);
    calibrating.imu_valid = false;
    calibrating.imu_heading_deg = 0.0;
    CHECK_FALSE(loc.reset(Pose{5.0, 5.0, 0.0}, calibrating));
    CHECK_FALSE(loc.started());

    loc.request_reset(Pose{5.0, 5.0, 0.0});
    CHECK(loc.reset_pending());
    for (int i = 0; i < 5; ++i)
        loc.update(calibrating);
    CHECK_FALSE(loc.started());
    CHECK(loc.reset_pending());

    // Kalibrierung fertig: IMU meldet einen beliebigen Winkel, der als Bezug übernommen wird (kein Sprung).
    loc.update(straight(0.0, 123.0));
    REQUIRE(loc.started());
    CHECK_FALSE(loc.reset_pending());
    for (int i = 1; i <= 10; ++i)
        loc.update(straight(0.1 * i, 123.0));
    CHECK_FALSE(loc.degraded());
    CHECK(loc.pending_event() == nullptr);
    CHECK(loc.pose().x_in == doctest::Approx(6.0));
    CHECK(loc.pose().y_in == doctest::Approx(5.0));
}

TEST_CASE("Localization: Tracking-Rad beim Laufbeginn kurz getrennt -> Reset später, kein Rückfall") {
    Localization loc(test_config());
    loc.request_reset(Pose{});
    LocalizationInputs gone = straight(0.0);
    gone.parallel_valid = false;
    gone.parallel_in = 0.0;
    loc.update(gone);
    CHECK_FALSE(loc.started());
    LocalizationInputs back = straight(0.0);
    back.parallel_in = 77.0;  // Sensor meldet sich mit beliebiger Summe zurück
    loc.update(back);
    REQUIRE(loc.started());
    for (int i = 1; i <= 10; ++i) {
        LocalizationInputs in = straight(0.1 * i);
        in.parallel_in = 77.0 + 0.1 * i;
        loc.update(in);
    }
    CHECK_FALSE(loc.degraded());
    CHECK(loc.pose().x_in == doctest::Approx(1.0));
}

TEST_CASE("Localization: neuer Lauf verwirft Pose, Rückfall und offenes Token des alten Laufs") {
    Localization loc(test_config());
    loc.reset(Pose{}, straight(0.0));
    LocalizationInputs bad = straight(0.1);
    bad.parallel_in += 5.0;
    loc.update(bad);
    REQUIRE(loc.degraded());
    REQUIRE(loc.pending_event() != nullptr);

    loc.request_reset(Pose{-10.0, 0.0, 180.0});
    CHECK_FALSE(loc.started());
    CHECK(loc.pending_event() == nullptr);
    loc.update(straight(3.0));
    REQUIRE(loc.started());
    CHECK_FALSE(loc.degraded());
    CHECK(loc.pose().x_in == doctest::Approx(-10.0));
}

namespace {
// Log-Attrappe: nimmt Zeilen an oder lehnt sie ab (wie eine volle Schlange) und merkt sich die letzte.
struct FakeLog {
    bool accept = true;
    int records = 0;
    LogRecord last;
    bool record(const LogRecord& r) {
        last = r;
        ++records;
        return accept;
    }
};
}  // namespace

TEST_CASE("Fake-HAL bis Logzeile: Querrad abgezogen -> Rückfall, Token in genau einer angenommenen Zeile") {
    FakeMotor left, right;
    FakeRotation par, perp;
    FakeImu imu;
    const LocalizationDevices dev{&left, &right, &par, &perp, &imu};
    const SensorScale s = test_scale();
    const double track_deg_per_in = 360.0 / (pi * s.tracking_wheel_diameter_in);
    const double drive_deg_per_in = 360.0 / (pi * s.drive_wheel_diameter_in * s.drive_wheel_per_motor_rev);

    Localization loc(test_config());
    loc.request_reset(Pose{});
    FakeLog log;
    auto drive_to = [&](double in) {
        left.pos_deg = right.pos_deg = in * drive_deg_per_in;
        par.pos_deg = in * track_deg_per_in;
    };
    drive_to(0.0);
    loc.update(read_localization_inputs(dev, s));
    for (int i = 1; i <= 10; ++i) {
        drive_to(0.1 * i);
        loc.update(read_localization_inputs(dev, s));
    }
    REQUIRE(loc.started());
    CHECK(loc.pose().x_in == doctest::Approx(1.0));

    LogRecord ok_row;
    CHECK(record_with_localization(log, ok_row, loc));
    CHECK(std::string(log.last.event).empty());
    CHECK(log.last.x_in == doctest::Approx(1.0));

    perp.is_connected = false;  // Kabel gezogen
    drive_to(1.1);
    loc.update(read_localization_inputs(dev, s));
    REQUIRE(loc.degraded());
    CHECK(loc.fallback_reason() == TrackedFallbackReason::perpendicular_invalid);

    // Schlange voll: Zeile abgelehnt, Token bleibt offen.
    log.accept = false;
    LogRecord dropped;
    LogRecord::set_text(dropped.event, "PHASE:AUTONOMOUS");
    CHECK_FALSE(record_with_localization(log, dropped, loc));
    CHECK(std::string(log.last.event) == "PHASE:AUTONOMOUS;ODO:FALLBACK:PERPENDICULAR_INVALID");
    REQUIRE(loc.pending_event() != nullptr);

    // Nächste Zeile wird angenommen: Token steht drin und ist danach erledigt.
    log.accept = true;
    drive_to(1.2);
    loc.update(read_localization_inputs(dev, s));
    LogRecord next;
    CHECK(record_with_localization(log, next, loc));
    CHECK(std::string(log.last.event) == "ODO:FALLBACK:PERPENDICULAR_INVALID");
    CHECK(loc.pending_event() == nullptr);
    CHECK(log.last.x_in == doctest::Approx(1.2));

    LogRecord later;
    CHECK(record_with_localization(log, later, loc));
    CHECK(std::string(log.last.event).empty());
}

TEST_CASE("record_with_localization mit echtem Logger: nicht geöffnet -> abgelehnt, Token bleibt") {
    Localization loc(test_config());
    loc.reset(Pose{}, straight(0.0));
    LocalizationInputs in = straight(0.1);
    in.imu_valid = false;
    loc.update(in);
    REQUIRE(loc.pending_event() != nullptr);
    Logger<4> logger("stacker", "-");
    LogRecord rec;
    CHECK_FALSE(record_with_localization(logger, rec, loc));
    CHECK(loc.pending_event() != nullptr);
}

TEST_CASE("Localization: request_reset ohne gültige config bewirkt nichts") {
    LocalizationConfig c = test_config();
    c.scale.imu_sign = 0;
    Localization loc(c);
    loc.request_reset(Pose{});
    CHECK_FALSE(loc.reset_pending());
    loc.update(straight(1.0));
    CHECK_FALSE(loc.started());
}

TEST_CASE("Fake-HAL: Drehung auf der Stelle um 90° über die Geräte (Vorzeichen -1 an Rad und IMU)") {
    FakeMotor left, right;
    FakeRotation par, perp;
    FakeImu imu;
    const LocalizationDevices dev{&left, &right, &par, &perp, &imu};
    SensorScale s = test_scale();
    s.parallel_sign = -1;  // Sensor andersherum eingebaut
    s.imu_sign = -1;       // IMU zählt im Uhrzeigersinn positiv
    LocalizationConfig c = test_config();
    c.scale = s;
    const TrackingGeometry g = c.odometry.geometry;
    const double track_in = c.odometry.drive.track_width_in;
    const double track_deg_per_in = 360.0 / (pi * s.tracking_wheel_diameter_in);
    const double drive_deg_per_in = 360.0 / (pi * s.drive_wheel_diameter_in * s.drive_wheel_per_motor_rev);

    Localization loc(c);
    loc.request_reset(Pose{12.0, 24.0, 0.0});
    for (int i = 0; i <= 90; ++i) {
        const double th = deg_to_rad(static_cast<double>(i));
        left.pos_deg = -th * track_in / 2.0 * drive_deg_per_in;
        right.pos_deg = th * track_in / 2.0 * drive_deg_per_in;
        par.pos_deg = -(-th * g.parallel_y_in) * track_deg_per_in;  // Rohwert mit umgekehrtem Vorzeichen
        perp.pos_deg = th * g.perpendicular_x_in * track_deg_per_in;
        imu.deg = -static_cast<double>(i);  // im Uhrzeigersinn gezählt
        loc.update(read_localization_inputs(dev, s));
    }
    REQUIRE(loc.started());
    CHECK_FALSE(loc.degraded());
    CHECK(loc.pose().x_in == doctest::Approx(12.0).epsilon(1e-6));
    CHECK(loc.pose().y_in == doctest::Approx(24.0).epsilon(1e-6));
    CHECK(loc.pose().heading_deg == doctest::Approx(90.0));
}

TEST_CASE("Fake-HAL: Geradeausfahrt 24 in über die Geräte") {
    FakeMotor left, right;
    FakeRotation par, perp;
    FakeImu imu;
    const LocalizationDevices dev{&left, &right, &par, &perp, &imu};
    const LocalizationConfig c = test_config();
    const SensorScale s = c.scale;
    const double track_deg_per_in = 360.0 / (pi * s.tracking_wheel_diameter_in);
    const double drive_deg_per_in = 360.0 / (pi * s.drive_wheel_diameter_in * s.drive_wheel_per_motor_rev);

    Localization loc(c);
    loc.request_reset(Pose{12.0, 24.0, 0.0});
    imu.deg = 15.0;  // IMU-Versatz zum Feld fällt beim Reset heraus
    for (int i = 0; i <= 100; ++i) {
        const double d_in = 0.24 * i;
        left.pos_deg = d_in * drive_deg_per_in;
        right.pos_deg = d_in * drive_deg_per_in;
        par.pos_deg = d_in * track_deg_per_in;
        perp.pos_deg = 0.0;
        loc.update(read_localization_inputs(dev, s));
    }
    REQUIRE(loc.started());
    CHECK_FALSE(loc.degraded());
    CHECK(loc.pending_event() == nullptr);
    CHECK(loc.pose().x_in == doctest::Approx(36.0).epsilon(1e-9));
    CHECK(loc.pose().y_in == doctest::Approx(24.0).epsilon(1e-9));
    CHECK(loc.pose().heading_deg == doctest::Approx(0.0));
}

TEST_CASE("Localization: IMU den ganzen Lauf getrennt -> nach der Wartezeit Start auf den Encodern, Rückfall imu") {
    const LocalizationConfig c = test_config();
    Localization loc(c);
    loc.request_reset(Pose{0.0, 0.0, 90.0});
    LocalizationInputs in = straight(0.0);
    in.imu_valid = false;
    in.imu_heading_deg = std::numeric_limits<double>::quiet_NaN();
    for (int i = 0; i < c.reset_wait_cycles - 1; ++i) {
        loc.update(in);
        CHECK_FALSE(loc.started());
    }
    loc.update(in);  // Wartezeit abgelaufen
    REQUIRE(loc.started());
    CHECK(loc.degraded());
    CHECK(loc.fallback_reason() == TrackedFallbackReason::imu);
    REQUIRE(loc.pending_event() != nullptr);
    CHECK(std::string(loc.pending_event()) == "ODO:FALLBACK:IMU");
    loc.clear_event();
    for (int i = 1; i <= 10; ++i) {
        LocalizationInputs step = in;
        step.left_in = step.right_in = 0.2 * i;
        step.parallel_in = 0.2 * i;
        loc.update(step);
    }
    CHECK(loc.pending_event() == nullptr);
    CHECK(std::isfinite(loc.pose().x_in));
    CHECK(loc.pose().x_in == doctest::Approx(0.0).epsilon(1e-9));
    CHECK(loc.pose().y_in == doctest::Approx(2.0));  // Encoder: 2 in in Richtung 90°
}

TEST_CASE("Localization: Parallelrad den ganzen Lauf tot -> nach der Wartezeit Rückfall parallel_invalid") {
    const LocalizationConfig c = test_config();
    Localization loc(c);
    loc.request_reset(Pose{});
    LocalizationInputs in = straight(0.0);
    in.parallel_valid = false;
    for (int i = 0; i < c.reset_wait_cycles; ++i)
        loc.update(in);
    REQUIRE(loc.started());
    CHECK(loc.fallback_reason() == TrackedFallbackReason::parallel_invalid);
    REQUIRE(loc.pending_event() != nullptr);
    CHECK(std::string(loc.pending_event()) == "ODO:FALLBACK:PARALLEL_INVALID");
    for (int i = 1; i <= 10; ++i) {
        LocalizationInputs step = in;
        step.left_in = step.right_in = 0.1 * i;
        loc.update(step);
    }
    CHECK(loc.pose().x_in == doctest::Approx(1.0));
}

TEST_CASE("Localization: auch Antriebsencoder ungültig -> kein Start, auch nach der Wartezeit") {
    const LocalizationConfig c = test_config();
    Localization loc(c);
    loc.request_reset(Pose{});
    LocalizationInputs in = straight(0.0);
    in.drive_valid = false;
    in.imu_valid = false;
    for (int i = 0; i < 3 * c.reset_wait_cycles; ++i)
        loc.update(in);
    CHECK_FALSE(loc.started());
    CHECK(loc.reset_pending());
}
