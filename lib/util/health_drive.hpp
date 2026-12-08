#pragma once

#include <cstddef>

#include "hal/interface/motor_group.hpp"
#include "util/health_monitor.hpp"

// Antriebsmotoren im HealthMonitor (F-19, ADR-061): jeder Motor einzeln. Die MotorGroup selbst wird nie angemeldet: sie
// führt beim Lesen einen Bezug nach, den nur der Steuer-Task anfassen darf, und sie verdeckt den Ausfall einzelner Motoren.
namespace frostbyte {

// Kurz wegen der Controller-Zeile (15 Zeichen, "HEISS R4" neben der Restzeit). Index wie "Antrieb L1.." in config/.
inline constexpr const char* kLeftHealthNames[] = {"L1", "L2", "L3", "L4", "L5", "L6"};
inline constexpr const char* kRightHealthNames[] = {"R1", "R2", "R3", "R4", "R5", "R6"};
static_assert(sizeof(kLeftHealthNames) / sizeof(kLeftHealthNames[0]) == hal::MotorGroup::capacity &&
                  sizeof(kRightHealthNames) / sizeof(kRightHealthNames[0]) == hal::MotorGroup::capacity,
              "je Platz der MotorGroup ein Name");

// Platz im Monitor: voller Antrieb plus Lift, Greifer, Intake und Arm (je ein Motor).
inline constexpr std::size_t health_motor_capacity = 2 * hal::MotorGroup::capacity + 4;

// Beim Start, vor dem Health-Task. false: mindestens ein Motor fand keinen Platz (die anderen sind angemeldet).
template <class Monitor>
[[nodiscard]] bool add_drive_motors(Monitor& monitor, const hal::MotorGroup& left, const hal::MotorGroup& right) {
    bool all = true;
    for (int i = 0; i < left.size(); ++i)
        all = monitor.add_motor(*left.member(i), kLeftHealthNames[i]) && all;
    for (int i = 0; i < right.size(); ++i)
        all = monitor.add_motor(*right.member(i), kRightHealthNames[i]) && all;
    return all;
}

}  // namespace frostbyte
