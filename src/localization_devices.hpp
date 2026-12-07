#pragma once

#include <cstdint>
#include <optional>

#include "estimation/localization_setup.hpp"
#include "hal/pros/pros_devices.hpp"
#include "util/guarded_output.hpp"
#include "util/health_drive.hpp"

// PROS-Geräte der Lokalisierung (D-30, ADR-060). create() einmal in initialize(), vor dem Start des Steuer-Tasks; kein new.
// Angelegt wird nur, was localization_ports() mit einem Port != 0 nennt (Ports und Ausstattung aus config/).
namespace frostbyte {

class RobotSensors {
public:
    void create(const LocalizationPorts& p, const DriveMotorSetup& motor, LocalizationDevices& loc,
                DistanceBank& dist) {
        // Motoren: das Vorzeichen des Ports kehrt die Richtung um (PROS). Sensoren: Betrag, die Richtung steht in
        // config::localization.scale (eine Quelle, sonst würde sie zweimal gedreht).
        if (drive_motor_set(motor) && p.left.count && p.right.count) {
            loc.left = &create_side(p.left, motor, left_motors_, left_);
            loc.right = &create_side(p.right, motor, right_motors_, right_);
        }
        if (p.parallel)
            loc.parallel = &parallel_.emplace(sensor_port(p.parallel));
        if (p.perpendicular)
            loc.perpendicular = &perpendicular_.emplace(sensor_port(p.perpendicular));
        if (p.parallel2)
            loc.parallel2 = &parallel2_.emplace(sensor_port(p.parallel2));
        if (p.imu)
            loc.imu = &imu_.emplace(sensor_port(p.imu));
        if (p.imu2)
            loc.imu2 = &imu2_.emplace(sensor_port(p.imu2));
        if (p.gps)
            loc.gps = &gps_.emplace(sensor_port(p.gps));
        for (int i = 0; i < kDistanceSides; ++i)
            if (p.distance[i])
                dist.sensor[i] = &distance_[i].emplace(sensor_port(p.distance[i]));
    }

    // Motoren der Ausgabestufe (M-10). nullptr = nicht angelegt (Port oder drive_motor in config/ offen).
    // TODO(M-12, M-13): Wer Lift, Arm, Claw oder Intake einen Port gibt, trägt den Motor hier ein. Sonst läge er
    // nicht hinter dem Guard (guarded_write schreibt nur, was hier steht).
    OutputMotors output_motors() {
        OutputMotors m;
        if (left_.size() && right_.size()) {
            m.left = &left_;
            m.right = &right_;
        }
        return m;
    }

    // Nach create(), vor dem Health-Task: die angelegten Antriebsmotoren einzeln anmelden (F-19). false: Platz fehlte.
    template <class Monitor>
    [[nodiscard]] bool register_drive_health(Monitor& monitor) const {
        return add_drive_motors(monitor, left_, right_);
    }

    // Nach create(), vor dem Start des Steuer-Tasks: IMUs nacheinander kalibrieren (blockiert je etwa 2 s). Ohne das
    // lieferte die IMU keinen Bezug. Ein Fehlschlag ist nicht fatal: Localization wartet bzw. geht in den Rückfall.
    bool has_imu() const { return imu_.has_value() || imu2_.has_value(); }
    void calibrate_imus() {
        if (imu_)
            imu_->calibrate();
        if (imu2_)
            imu2_->calibrate();
    }

private:
    using SideMotors = std::optional<hal::ProsMotor>[kMaxDriveMotorsPerSide];

    static hal::MotorGroup& create_side(const DriveSidePorts& side, const DriveMotorSetup& motor, SideMotors& motors,
                                        hal::MotorGroup& group) {
        for (int i = 0; i < side.count; ++i)
            group.add(
                motors[i].emplace(static_cast<std::int8_t>(side.port[i]), gearset(motor.gear), brake(motor.stop)));
        return group;
    }
    static std::uint8_t sensor_port(int port) { return static_cast<std::uint8_t>(port_abs(port)); }
    static pros::v5::MotorGears gearset(MotorGear g) {
        if (g == MotorGear::red_100)
            return pros::v5::MotorGears::red;
        return g == MotorGear::green_200 ? pros::v5::MotorGears::green : pros::v5::MotorGears::blue;
    }
    static pros::v5::MotorBrake brake(MotorStopMode m) {
        if (m == MotorStopMode::hold)
            return pros::v5::MotorBrake::hold;
        return m == MotorStopMode::brake ? pros::v5::MotorBrake::brake : pros::v5::MotorBrake::coast;
    }

    SideMotors left_motors_;
    SideMotors right_motors_;
    hal::MotorGroup left_;
    hal::MotorGroup right_;
    std::optional<hal::ProsRotation> parallel_;
    std::optional<hal::ProsRotation> perpendicular_;
    std::optional<hal::ProsRotation> parallel2_;
    std::optional<hal::ProsImu> imu_;
    std::optional<hal::ProsImu> imu2_;
    std::optional<hal::ProsGps> gps_;
    std::optional<hal::ProsDistance> distance_[kDistanceSides];
};

}  // namespace frostbyte
