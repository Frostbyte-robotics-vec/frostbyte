#include <cmath>
#include <cstdint>
#include <initializer_list>
#include <limits>

#include "doctest/doctest.h"
#include "hal/interface/motor.hpp"
#include "util/guarded_output.hpp"
#include "util/run_clock.hpp"

// M-10: der eine Ausgabeweg Guard -> Motoren und die selbst gezaehlte Laufzeit.
using namespace frostbyte;

namespace {

// Zaehlt stop() getrennt von set_voltage_v(): 0 V beim Fahren darf nie stop() sein (Coast, D-33).
class CountingMotor : public hal::Motor {
public:
    void set_voltage_v(double v) override {
        volts = v;
        ++sets;
    }
    void stop() override {
        volts = 0.0;
        ++stops;
    }
    double position_deg() const override { return 0.0; }
    double velocity_deg_s() const override { return 0.0; }
    double temperature_c() const override { return 25.0; }
    double current_a() const override { return 0.0; }
    bool connected() const override { return true; }

    double volts = 0.0;
    int sets = 0;
    int stops = 0;
};

struct Rig {
    CountingMotor left, right, lift, arm, claw, intake;
    OutputMotors motors{&left, &right, &lift, &arm, &claw, &intake};
};

// Alles gemessen und im erlaubten Bereich (Testwerte, nicht aus config/).
RuleGuardConfig cfg() {
    RuleGuardConfig c;
    c.lift_top_offset_in = 20.0;
    c.lift_footprint_ceiling_in = std::numeric_limits<double>::infinity();
    c.arm_min_deg = -10.0;
    c.arm_max_deg = 90.0;
    return c;
}

GuardInput input(double remaining_s) {
    GuardInput in;
    in.remaining_s = remaining_s;
    in.lift_ok = true;
    in.lift_height_in = 10.0;
    in.arm_ok = true;
    in.arm_deg = 45.0;
    return in;
}

GuardCommand all_moving() {
    return GuardCommand{.left_v = 6.0, .right_v = 5.0, .lift_v = 4.0, .arm_v = 3.0, .claw_v = 2.0, .intake_v = 1.0};
}

}  // namespace

TEST_CASE("Ausgabe: jeder Motor bekommt seine Spannung") {
    RuleGuard guard(cfg());
    Rig rig;
    guarded_write(guard, all_moving(), input(30.0), rig.motors);
    CHECK(rig.left.volts == 6.0);
    CHECK(rig.right.volts == 5.0);
    CHECK(rig.lift.volts == 4.0);
    CHECK(rig.arm.volts == 3.0);
    CHECK(rig.claw.volts == 2.0);
    CHECK(rig.intake.volts == 1.0);
    CHECK(rig.left.stops + rig.right.stops + rig.lift.stops + rig.arm.stops + rig.claw.stops + rig.intake.stops == 0);
}

TEST_CASE("Ausgabe: 0 V geht als set_voltage_v(0), nie als stop() (Coast beim Fahren)") {
    RuleGuard guard(cfg());
    Rig rig;
    guarded_write(guard, GuardCommand{}, input(30.0), rig.motors);
    for (const CountingMotor* m : {&rig.left, &rig.right, &rig.lift, &rig.arm, &rig.claw, &rig.intake}) {
        CHECK(m->sets == 1);
        CHECK(m->stops == 0);
        CHECK(m->volts == 0.0);
    }
}

TEST_CASE("Ausgabe: bei 0:00 und bei Disabled stehen alle Motoren, auch Claw und Intake") {
    for (const bool disabled : {false, true}) {
        CAPTURE(disabled);
        RuleGuard guard(cfg());
        Rig rig;
        GuardInput in = input(disabled ? 30.0 : 0.0);
        in.disabled = disabled;
        const GuardResult r = guarded_write(guard, all_moving(), in, rig.motors);
        CHECK((r.intervened & (disabled ? kRuleDisabled : kRuleMatchEnd)) != 0);
        for (const CountingMotor* m : {&rig.left, &rig.right, &rig.lift, &rig.arm, &rig.claw, &rig.intake}) {
            CHECK(m->stops == 1);
            CHECK(m->sets == 0);
        }
    }
}

TEST_CASE("Ausgabe: nur Claw bzw. nur Intake zaehlt bei Halt als Eingriff") {
    for (const GuardCommand want :
         {GuardCommand{.brake = true, .claw_v = 2.0}, GuardCommand{.brake = true, .intake_v = 2.0}}) {
        RuleGuard guard(cfg());
        Rig rig;
        CHECK((guarded_write(guard, want, input(0.0), rig.motors).intervened & kRuleMatchEnd) != 0);
        CHECK(rig.claw.volts == 0.0);
        CHECK(rig.intake.volts == 0.0);
    }
}

TEST_CASE("Ausgabe: drive_brake bremst nur den Antrieb") {
    RuleGuard guard(cfg());
    Rig rig;
    GuardCommand want = all_moving();
    want.drive_brake = true;
    guarded_write(guard, want, input(30.0), rig.motors);
    CHECK(rig.left.stops == 1);
    CHECK(rig.right.stops == 1);
    CHECK(rig.left.sets == 0);
    CHECK(rig.lift.volts == 4.0);
    CHECK(rig.claw.volts == 2.0);
    CHECK(rig.lift.stops == 0);
}

TEST_CASE("Ausgabe: nicht verbaute Motoren (nullptr) werden uebersprungen") {
    RuleGuard guard(cfg());
    CountingMotor left;
    OutputMotors motors;
    motors.left = &left;
    guarded_write(guard, all_moving(), input(30.0), motors);
    CHECK(left.volts == 6.0);
    guarded_write(guard, all_moving(), input(0.0), motors);
    CHECK(left.stops == 1);
}

TEST_CASE("Laufzeit: 60 s ab Verlassen von Disabled, in Disabled unbekannt") {
    RunClock clock;
    CHECK(std::isnan(clock.update(false, 1000)));
    CHECK(clock.update(true, 5000) == doctest::Approx(60.0));
    CHECK(clock.update(true, 35000) == doctest::Approx(30.0));
    CHECK(clock.update(true, 64990) == doctest::Approx(0.01));
    CHECK(clock.update(true, 65000) <= 0.0);
    CHECK(std::isnan(clock.update(false, 66000)));
    CHECK(clock.update(true, 70000) == doctest::Approx(60.0));  // neuer Lauf; die Sperre haelt der RuleGuard
}

TEST_CASE("Laufzeit: ueberlebt den Ueberlauf der Millisekunden-Uhr") {
    RunClock clock;
    const std::uint32_t start = std::numeric_limits<std::uint32_t>::max() - 999u;
    CHECK(clock.update(true, start) == doctest::Approx(60.0));
    CHECK(clock.update(true, start + 2000u) == doctest::Approx(58.0));
}

TEST_CASE("Ohne Feldsteuerung: nach 60 s Halt, auch Disabled und neues Enable fahren nicht mehr (Latch)") {
    RuleGuard guard(cfg());
    RunClock clock;
    Rig rig;
    const auto step = [&](bool enabled, std::uint32_t now_ms) {
        GuardInput in = input(clock.update(enabled, now_ms));
        in.disabled = !enabled;
        guarded_write(guard, all_moving(), in, rig.motors);
    };
    for (std::uint32_t t = 0; t < 60000; t += 10)
        step(true, t);
    CHECK(rig.left.volts == 6.0);
    CHECK(rig.left.stops == 0);
    step(true, 60000);
    CHECK(rig.left.volts == 0.0);
    CHECK(rig.left.stops == 1);
    step(false, 61000);
    step(true, 62000);
    CHECK(rig.left.volts == 0.0);
    CHECK(guard.match_ended());
}
