#pragma once

#include "hal/interface/motor.hpp"
#include "util/rule_guard.hpp"

// Ausgabestufe (M-10, ADR-027 Nachtrag): der einzige Weg von einem Befehl zu den Motoren. Erst RuleGuard::filter(), dann
// schreiben. brake -> stop() an allen Motoren; drive_brake -> stop() nur am Antrieb; sonst set_voltage_v(), auch mit 0 V
// (0 V ist nie stop(): beim Fahren soll der Antrieb ausrollen). Aufruf einmal je Takt im Steuer-Task.
namespace frostbyte {

// nullptr = nicht verbaut bzw. noch kein Port.
struct OutputMotors {
    hal::Motor* left = nullptr;
    hal::Motor* right = nullptr;
    hal::Motor* lift = nullptr;
    hal::Motor* arm = nullptr;
    hal::Motor* claw = nullptr;
    hal::Motor* intake = nullptr;
};

inline GuardResult guarded_write(RuleGuard& guard, const GuardCommand& want, const GuardInput& in,
                                 const OutputMotors& motors) {
    const GuardResult r = guard.filter(want, in);
    const auto write = [](hal::Motor* motor, double volts, bool stop) {
        if (!motor)
            return;
        if (stop)
            motor->stop();
        else
            motor->set_voltage_v(volts);
    };
    const bool drive_stop = r.cmd.brake || r.cmd.drive_brake;
    write(motors.left, r.cmd.left_v, drive_stop);
    write(motors.right, r.cmd.right_v, drive_stop);
    write(motors.lift, r.cmd.lift_v, r.cmd.brake);
    write(motors.arm, r.cmd.arm_v, r.cmd.brake);
    write(motors.claw, r.cmd.claw_v, r.cmd.brake);
    write(motors.intake, r.cmd.intake_v, r.cmd.brake);
    return r;
}

}  // namespace frostbyte
