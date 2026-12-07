#include <set>
#include <string>

#include "doctest/doctest.h"
#include "fake_localization_hal.hpp"
#include "util/health_drive.hpp"

// F-19: jeder Antriebsmotor steht einzeln im HealthMonitor. Alle Zahlen sind Testwerte.
using namespace frostbyte;
using namespace frostbyte::test;

namespace {

struct Drive {
    FakeMotor left_motor[hal::MotorGroup::capacity];
    FakeMotor right_motor[hal::MotorGroup::capacity];
    hal::MotorGroup left;
    hal::MotorGroup right;
    explicit Drive(int per_side) {
        for (int i = 0; i < per_side; ++i) {
            REQUIRE(left.add(left_motor[i]));
            REQUIRE(right.add(right_motor[i]));
        }
    }
};

template <std::size_t N>
std::string text_after_two_polls(HealthMonitor<N>& monitor) {
    HealthInput in;
    in.battery_v = 12.5;
    monitor.update(in);
    const HealthStatus s = monitor.update(in);
    char buf[32];
    return monitor.text(s, buf, sizeof buf);
}

// Eigene Werte statt der Standardwerte der Struktur: ändert sich ein Standard, ändert sich kein Test still.
HealthConfig cfg() {
    HealthConfig c;
    c.temp_warn_c = 55.0;
    c.temp_clear_c = 50.0;
    c.battery_warn_v = 11.0;
    c.battery_clear_v = 11.5;
    c.lost_polls = 2;
    return c;
}

}  // namespace

TEST_CASE("Health Antrieb: Ausfall eines beliebigen Motors meldet genau ihn, mit eindeutigem Namen") {
    std::set<std::string> texts;
    for (int side = 0; side < 2; ++side)
        for (int i = 0; i < hal::MotorGroup::capacity; ++i) {
            Drive drive(hal::MotorGroup::capacity);
            HealthMonitor<health_motor_capacity> monitor(cfg());
            REQUIRE(add_drive_motors(monitor, drive.left, drive.right));
            (side == 0 ? drive.left_motor : drive.right_motor)[i].is_connected = false;
            const std::string text = text_after_two_polls(monitor);
            CHECK(text == std::string("AUS ") + (side == 0 ? "L" : "R") + std::to_string(i + 1));
            texts.insert(text);
        }
    CHECK(texts.size() == 2u * hal::MotorGroup::capacity);
}

TEST_CASE("Health Antrieb: ohne angelegte Motoren wird nichts angemeldet und nichts gemeldet") {
    hal::MotorGroup left, right;
    HealthMonitor<1> monitor(cfg());
    CHECK(add_drive_motors(monitor, left, right));
    CHECK(text_after_two_polls(monitor).empty());
}

TEST_CASE("Health Antrieb: nach dem vollen Antrieb bleibt Platz für Lift, Greifer, Intake und Arm") {
    Drive drive(hal::MotorGroup::capacity);
    HealthMonitor<health_motor_capacity> monitor(cfg());
    REQUIRE(add_drive_motors(monitor, drive.left, drive.right));
    FakeMotor extra[4];
    for (auto& m : extra)
        CHECK(monitor.add_motor(m, "x"));
}

TEST_CASE("Health Antrieb: abgelehnte Anmeldung wird gemeldet, die übrigen Motoren bleiben überwacht") {
    Drive drive(4);
    HealthMonitor<6> monitor(cfg());
    CHECK_FALSE(add_drive_motors(monitor, drive.left, drive.right));
    drive.right_motor[1].is_connected = false;  // sechster angemeldeter Motor: R2
    CHECK(text_after_two_polls(monitor) == "AUS R2");
}
