#pragma once

#include <cstdint>
#include <limits>

#include "util/rule_guard.hpp"

// Restzeit eines Laufs (M-10, ADR-027 Nachtrag). PROS liefert keine Matchzeit, also zählt der Roboter selbst: ein Lauf
// beginnt, wenn er Disabled verlässt (Fahrer oder Autonomie; ein direkter Wechsel zwischen beiden startet nicht neu).
// In Disabled ist die Restzeit unbekannt (NaN). Die Sperre nach 0:00 hält der RuleGuard, nicht diese Uhr.
namespace frostbyte {

class RunClock {
public:
    // Einmal je Takt. now_ms darf überlaufen.
    double update(bool enabled, std::uint32_t now_ms) {
        if (!enabled) {
            running_ = false;
            return std::numeric_limits<double>::quiet_NaN();
        }
        if (!running_) {
            running_ = true;
            start_ms_ = now_ms;
        }
        return kRunLimitS - (now_ms - start_ms_) / 1000.0;
    }

private:
    bool running_ = false;
    std::uint32_t start_ms_ = 0;
};

}  // namespace frostbyte
