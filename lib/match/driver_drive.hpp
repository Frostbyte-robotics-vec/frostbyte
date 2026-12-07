#pragma once

#include "core/snapshot.hpp"
#include "match/driver_map.hpp"
#include "subsystems/drive.hpp"
#include "util/rule_guard.hpp"

// Schicht match (D-33): Fahrerfahren. Controller-Eingabe -> DriverMap -> DriveSubsystem -> Befehlswunsch für den RuleGuard.
// Nur in der Fahrerphase; sonst ist der Wunsch leer (0 V). HOLD wird zu drive_brake (nur Antrieb), nie zu brake.
// Einmal je Takt aufrufen; geschrieben wird nur über guarded_write().
namespace frostbyte {

class DriverDrive {
public:
    DriverDrive(const Binding* bindings, int binding_count, const DriverProfile* profiles, int profile_count)
        : map_(bindings, binding_count, profiles, profile_count), drive_(map_.drive_config(), 0.0) {}

    GuardCommand update(bool driver_phase, const ControllerInput& in, double now_s) {
        const DriverIntent intent = map_.update(in);
        drive_.request(driver_phase ? intent.drive : DriveRequest{}, now_s);
        const DriveOutput out = drive_.update(now_s);
        GuardCommand want;
        want.left_v = out.left_v;
        want.right_v = out.right_v;
        want.drive_brake = out.hold;
        return want;
    }

private:
    DriverMap map_;
    DriveSubsystem drive_;
};

}  // namespace frostbyte
