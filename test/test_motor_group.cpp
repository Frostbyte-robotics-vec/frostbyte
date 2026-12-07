#include <limits>

#include "doctest/doctest.h"
#include "estimation/localization.hpp"
#include "fake_localization_hal.hpp"
#include "hal/interface/motor_group.hpp"

// D-31 (ADR-061): mehrere Motoren einer Antriebsseite als ein Motor. Alle Zahlen sind Testwerte.
using namespace frostbyte;
using namespace frostbyte::test;

namespace {

struct SpyMotor : FakeMotor {
    void set_voltage_v(double v) override { volts = v; }
    void stop() override { ++stops; }
    double velocity_deg_s() const override { return vel; }
    double temperature_c() const override { return temp; }
    double current_a() const override { return amps; }
    double volts = 0.0;
    int stops = 0;
    double vel = 0.0;
    double temp = 30.0;
    double amps = 0.0;
};

struct Side {
    SpyMotor m[4];
    hal::MotorGroup group;
    Side() {
        for (SpyMotor& motor : m)
            REQUIRE(group.add(motor));
    }
    void drive(double delta_deg) {
        for (SpyMotor& motor : m)
            motor.pos_deg += delta_deg;
    }
};

}  // namespace

TEST_CASE("MotorGroup: leer ist nicht verbunden, mehr als die Kapazität wird abgelehnt") {
    hal::MotorGroup empty;
    CHECK(empty.size() == 0);
    CHECK_FALSE(empty.connected());
    CHECK(empty.position_deg() == 0.0);

    SpyMotor m[hal::MotorGroup::capacity + 1];
    hal::MotorGroup g;
    for (int i = 0; i < hal::MotorGroup::capacity; ++i)
        CHECK(g.add(m[i]));
    CHECK_FALSE(g.add(m[hal::MotorGroup::capacity]));
    CHECK(g.size() == hal::MotorGroup::capacity);
}

TEST_CASE("MotorGroup: Spannung und stop() gehen an alle Motoren, auch an ausgefallene") {
    Side s;
    s.m[2].is_connected = false;
    s.group.set_voltage_v(6.5);
    s.group.stop();
    for (const SpyMotor& m : s.m) {
        CHECK(m.volts == 6.5);
        CHECK(m.stops == 1);
    }
}

TEST_CASE("MotorGroup: Encoder ist der mittlere Weg, unabhängig vom Startwert jedes Motors") {
    Side s;
    s.m[0].pos_deg = 1000.0;
    s.m[3].pos_deg = -500.0;
    CHECK(s.group.position_deg() == 0.0);  // erstes Lesen setzt nur den Bezug
    s.drive(90.0);
    s.m[0].pos_deg += 4.0;  // Spiel im Getriebe
    CHECK(s.group.position_deg() == doctest::Approx(91.0));
    CHECK(s.group.position_deg() == doctest::Approx(91.0));  // zweites Lesen im selben Takt ändert nichts
    s.drive(-91.0);
    CHECK(s.group.position_deg() == doctest::Approx(0.0));
}

TEST_CASE("MotorGroup: Ausfall eines Motors ist sichtbar und verfälscht den Encoderwert nicht") {
    for (const bool error_value : {false, true}) {
        CAPTURE(error_value);
        Side s;
        s.m[1].pos_deg = 5000.0;
        s.group.position_deg();
        s.drive(100.0);
        CHECK(s.group.position_deg() == doctest::Approx(100.0));
        CHECK(s.group.healthy_count() == 4);

        if (error_value)  // PROS liefert PROS_ERR_F (unendlich)
            s.m[1].pos_deg = std::numeric_limits<double>::infinity();
        else
            s.m[1].is_connected = false;
        CHECK(s.group.healthy_count() == 3);
        CHECK(s.group.size() == 4);
        CHECK(s.group.connected());
        CHECK(s.group.position_deg() == doctest::Approx(100.0));
        s.drive(10.0);
        CHECK(s.group.position_deg() == doctest::Approx(110.0));

        // Kommt mit zurückgesetztem Encoder wieder: kein Sprung.
        s.m[1].is_connected = true;
        s.m[1].pos_deg = 0.0;
        CHECK(s.group.position_deg() == doctest::Approx(110.0));
        CHECK(s.group.healthy_count() == 4);
        s.drive(10.0);
        CHECK(s.group.position_deg() == doctest::Approx(120.0));
    }
}

TEST_CASE("MotorGroup: Ausfall aller Motoren, danach zurückgesetzte Encoder, kein Sprung") {
    Side s;
    s.group.position_deg();
    s.drive(200.0);
    CHECK(s.group.position_deg() == doctest::Approx(200.0));
    for (SpyMotor& m : s.m)
        m.is_connected = false;
    CHECK_FALSE(s.group.connected());  // wie die Lokalisierung: ohne connected() kein position_deg()
    CHECK(s.group.healthy_count() == 0);
    for (SpyMotor& m : s.m) {
        m.is_connected = true;
        m.pos_deg = 0.0;
    }
    CHECK(s.group.connected());
    CHECK(s.group.position_deg() == doctest::Approx(200.0));
}

TEST_CASE("MotorGroup: Tempo gemittelt, Temperatur und Strom als Höchstwert der verbundenen Motoren") {
    Side s;
    for (int i = 0; i < 4; ++i) {
        s.m[i].vel = 100.0 + i * 10.0;
        s.m[i].temp = 40.0 + i;
        s.m[i].amps = 0.5 + i * 0.1;
    }
    CHECK(s.group.velocity_deg_s() == doctest::Approx(115.0));
    CHECK(s.group.temperature_c() == doctest::Approx(43.0));
    CHECK(s.group.current_a() == doctest::Approx(0.8));
    s.m[3].is_connected = false;
    CHECK(s.group.velocity_deg_s() == doctest::Approx(110.0));
    CHECK(s.group.temperature_c() == doctest::Approx(42.0));
    CHECK(s.group.current_a() == doctest::Approx(0.7));
}

TEST_CASE("Lokalisierung liest eine Motorgruppe je Seite wie einen Encoder") {
    Side left, right;
    LocalizationDevices d;
    d.left = &left.group;
    d.right = &right.group;
    SensorScale s;
    s.drive_wheel_diameter_in = 360.0 / pi;  // 1 Zoll je Grad
    s.drive_wheel_per_motor_rev = 1.0;
    read_localization_inputs(d, s);
    left.drive(12.0);
    right.drive(8.0);
    left.m[0].is_connected = false;
    const LocalizationInputs in = read_localization_inputs(d, s);
    CHECK(in.drive_valid);
    CHECK(in.left_in == doctest::Approx(12.0));
    CHECK(in.right_in == doctest::Approx(8.0));
}
