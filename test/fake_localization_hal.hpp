#pragma once

#include "core/logger.hpp"
#include "hal/interface/distance.hpp"
#include "hal/interface/gps.hpp"
#include "hal/interface/imu.hpp"
#include "hal/interface/motor.hpp"
#include "hal/interface/rotation_sensor.hpp"

// Geräte- und Log-Attrappen für die Lokalisierungs-Tests (D-18, D-20).
namespace frostbyte::test {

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

class FakeDistance : public hal::DistanceSensor {
public:
    hal::DistanceReading read() const override { return is_connected ? reading : hal::DistanceReading{}; }
    bool connected() const override { return is_connected; }
    hal::DistanceReading reading;
    bool is_connected = true;
};

class FakeGps : public hal::Gps {
public:
    hal::GpsReading read() const override { return reading; }
    hal::GpsReading reading;
};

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

}  // namespace frostbyte::test
