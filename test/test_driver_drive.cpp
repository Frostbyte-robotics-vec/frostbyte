#include <cstdint>
#include <initializer_list>
#include <limits>

#include "doctest/doctest.h"
#include "hal/interface/controller_input.hpp"
#include "match/driver_drive.hpp"
#include "util/guarded_output.hpp"

// D-33: Controller -> DriverMap -> Drive -> RuleGuard -> Motoren. Belegung und Profile sind Testwerte, nicht aus config/.
using namespace frostbyte;

namespace {

constexpr Binding kBindings[] = {{Action::hold, Button::b}};
constexpr DriverProfile kProfiles[] = {
    {"Test", {.deadband = 0.05, .exponent = 1.0, .max_speed = 1.0}, StickLayout::tank}};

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
    DriverDrive driver{kBindings, 1, kProfiles, 1};
    RuleGuard guard{RuleGuardConfig{}};
    CountingMotor left, right, lift;
    OutputMotors motors{.left = &left, .right = &right, .lift = &lift};

    void step(bool driver_phase, const ControllerInput& in, double now_s, double remaining_s = 30.0,
              bool disabled = false) {
        GuardInput gin;
        gin.remaining_s = remaining_s;
        gin.disabled = disabled;
        guarded_write(guard, driver.update(driver_phase, in, now_s), gin, motors);
    }
};

ControllerInput sticks(double left_y, double right_y) {
    ControllerInput in;
    in.left_y = left_y;
    in.right_y = right_y;
    return in;
}

}  // namespace

TEST_CASE("Fahren: jeder Stick treibt seine Seite (Tank)") {
    Rig rig;
    rig.step(true, sticks(1.0, -1.0), 0.0);
    CHECK(rig.left.volts == doctest::Approx(12.0));
    CHECK(rig.right.volts == doctest::Approx(-12.0));
}

TEST_CASE("Fahren: Loslassen ist 0 V ohne stop() (ausrollen)") {
    Rig rig;
    rig.step(true, sticks(1.0, 1.0), 0.0);
    rig.step(true, sticks(0.0, 0.0), 0.01);
    CHECK(rig.left.volts == 0.0);
    CHECK(rig.right.volts == 0.0);
    CHECK(rig.left.stops == 0);
    CHECK(rig.right.stops == 0);
}

TEST_CASE("Fahren: ausserhalb der Fahrerphase bewegt der Stick nichts") {
    Rig rig;
    rig.step(false, sticks(1.0, 1.0), 0.0);
    CHECK(rig.left.volts == 0.0);
    CHECK(rig.right.volts == 0.0);
    CHECK(rig.left.stops == 0);
}

TEST_CASE("Fahren: HOLD stoppt nur den Antrieb") {
    Rig rig;
    ControllerInput in;
    in.set(Button::b);
    rig.step(true, in, 0.0);
    CHECK(rig.left.stops == 1);
    CHECK(rig.right.stops == 1);
    CHECK(rig.lift.stops == 0);
}

TEST_CASE("Fahren: bei 0:00 und bei Disabled steht alles, auch mit gedrueckten Sticks") {
    for (const bool disabled : {false, true}) {
        CAPTURE(disabled);
        Rig rig;
        rig.step(true, sticks(1.0, 1.0), 0.0, disabled ? 30.0 : 0.0, disabled);
        CHECK(rig.left.volts == 0.0);
        CHECK(rig.left.stops == 1);
        CHECK(rig.right.stops == 1);
        CHECK(rig.left.sets == 0);
    }
}

TEST_CASE("Controller: Rohwerte werden auf -1..1 umgerechnet, Fehlerwerte sind 0 (nie Vollgas)") {
    CHECK(hal::axis_from_raw(127) == doctest::Approx(1.0));
    CHECK(hal::axis_from_raw(-127) == doctest::Approx(-1.0));
    CHECK(hal::axis_from_raw(0) == 0.0);
    CHECK(hal::axis_from_raw(std::numeric_limits<std::int32_t>::max()) == 0.0);  // PROS_ERR
    CHECK(hal::axis_from_raw(std::numeric_limits<std::int32_t>::min()) == 0.0);
    CHECK(hal::axis_from_raw(128) == 0.0);
    CHECK(hal::button_from_raw(1));
    CHECK_FALSE(hal::button_from_raw(0));
    CHECK_FALSE(hal::button_from_raw(std::numeric_limits<std::int32_t>::max()));
}
