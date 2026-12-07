#pragma once

#include "api.h"
#include "hal/interface/controller_input.hpp"

// Fahrer-Controller lesen (PROS, D-33). Header-only wie pros_devices.hpp (ADR-006).
// TODO(HW): Stickrichtungen (hoch und rechts positiv) und Tastenbelegung am Controller prüfen.
namespace frostbyte::hal {

class ProsControllerInput : public ControllerInputSource {
public:
    ControllerInput read() override {
        ControllerInput in;
        if (controller_.is_connected() != 1)
            return in;
        in.left_x = axis_from_raw(controller_.get_analog(pros::E_CONTROLLER_ANALOG_LEFT_X));
        in.left_y = axis_from_raw(controller_.get_analog(pros::E_CONTROLLER_ANALOG_LEFT_Y));
        in.right_x = axis_from_raw(controller_.get_analog(pros::E_CONTROLLER_ANALOG_RIGHT_X));
        in.right_y = axis_from_raw(controller_.get_analog(pros::E_CONTROLLER_ANALOG_RIGHT_Y));
        const auto button = [&](Button b, pros::controller_digital_e_t id) {
            in.set(b, button_from_raw(controller_.get_digital(id)));
        };
        button(Button::a, pros::E_CONTROLLER_DIGITAL_A);
        button(Button::b, pros::E_CONTROLLER_DIGITAL_B);
        button(Button::x, pros::E_CONTROLLER_DIGITAL_X);
        button(Button::y, pros::E_CONTROLLER_DIGITAL_Y);
        button(Button::up, pros::E_CONTROLLER_DIGITAL_UP);
        button(Button::down, pros::E_CONTROLLER_DIGITAL_DOWN);
        button(Button::left, pros::E_CONTROLLER_DIGITAL_LEFT);
        button(Button::right, pros::E_CONTROLLER_DIGITAL_RIGHT);
        button(Button::l1, pros::E_CONTROLLER_DIGITAL_L1);
        button(Button::l2, pros::E_CONTROLLER_DIGITAL_L2);
        button(Button::r1, pros::E_CONTROLLER_DIGITAL_R1);
        button(Button::r2, pros::E_CONTROLLER_DIGITAL_R2);
        return in;
    }

private:
    pros::Controller controller_{pros::E_CONTROLLER_MASTER};
};

}  // namespace frostbyte::hal
