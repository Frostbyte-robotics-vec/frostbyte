#pragma once

#include <algorithm>
#include <cmath>

#include "estimation/localization.hpp"
#include "estimation/wall_reset.hpp"
#include "hal/interface/distance.hpp"

// Ablauf des Routen-Befehls `wall_reset <front|back|left|right>` (D-21, ADR-056), gleich für Roboter (A-10) und Simulation:
// je Takt ein Messwert des Sensors, ungültige werden übersprungen; sind `samples` gültige beisammen, entscheidet wall_fix() einmal
// über den Median (robust gegen einzelne Ausreißer) und Localization::apply_wall_fix() übernimmt ein angenommenes Ergebnis.
// Läuft vorher das Timeout ab (RoutePlayer), entscheidet finish() mit dem, was da ist (keiner: invalid). Ohne verbauten Sensor
// oder ohne gestartete Lokalisierung endet der Befehl sofort abgelehnt. Feste Felder, kein new, keine Ausgabe.
namespace frostbyte {

enum class WallStepState { idle, running, accepted, rejected };

class WallResetStep {
public:
    static constexpr int kMaxSamples = 16;

    // sensor_present: Gerät angelegt (Port, Simulation: Sensormodell). Die Einbaulage muss außerdem endlich sein.
    void begin(const DistanceConfig& cfg, double half_field_in, DistanceSide side, bool sensor_present,
               const Localization& loc) {
        cfg_ = cfg;
        half_in_ = half_field_in;
        mount_ = cfg.mount[static_cast<int>(side)];
        need_ = std::clamp(cfg.samples, 1, kMaxSamples);
        n_ = 0;
        fix_ = WallFix{};
        token_[0] = '\0';
        state_ = WallStepState::running;
        if (!sensor_present || !distance_mount_valid(mount_))
            decide_rejected(WallResult::no_sensor);
        else if (!loc.started())
            decide_rejected(WallResult::no_localization);
    }

    // Sofort abgelehnt, ohne zu messen (z. B. keine Lokalisierung angelegt).
    void reject(WallResult why) {
        state_ = WallStepState::running;
        decide_rejected(why);
    }

    // Einmal je Steuertakt mit dem Messwert dieses Takts.
    WallStepState update(const hal::DistanceReading& r, Localization& loc) {
        if (state_ != WallStepState::running)
            return state_;
        if (r.valid && std::isfinite(r.distance_in)) {
            samples_[n_] = r;
            ++n_;
        }
        if (n_ >= need_)
            decide(loc);
        return state_;
    }

    // Timeout bzw. Abbruch: mit den bisherigen Messwerten entscheiden.
    WallStepState finish(Localization& loc) {
        if (state_ == WallStepState::running)
            decide(loc);
        return state_;
    }

    WallStepState state() const { return state_; }
    const WallFix& fix() const { return fix_; }
    // Token der Entscheidung (WALL:…); leer, solange noch nicht entschieden.
    const char* token() const { return token_; }

private:
    void decide(Localization& loc) {
        if (!loc.started()) {
            decide_rejected(WallResult::no_localization);
            return;
        }
        fix_ = wall_fix(loc.pose(), mount_, median(), half_in_, cfg_.wall);
        state_ = loc.apply_wall_fix(fix_) ? WallStepState::accepted : WallStepState::rejected;
        if (fix_.result == WallResult::accepted && state_ == WallStepState::rejected)
            fix_.result = WallResult::invalid;  // Localization hat abgelehnt (z. B. nicht endlich)
        wall_fix_token(fix_, token_);
    }

    void decide_rejected(WallResult why) {
        fix_ = WallFix{};
        fix_.result = why;
        state_ = WallStepState::rejected;
        wall_fix_token(fix_, token_);
    }

    // Median der Abstände; Konfidenz = kleinste gelieferte (-1, wenn keine). Keine Messung: ungültig.
    hal::DistanceReading median() {
        hal::DistanceReading out;
        if (n_ == 0)
            return out;
        double d[kMaxSamples];
        int conf = -1;
        for (int i = 0; i < n_; ++i) {
            d[i] = samples_[i].distance_in;
            if (samples_[i].confidence >= 0)
                conf = conf < 0 ? samples_[i].confidence : std::min(conf, samples_[i].confidence);
        }
        std::sort(d, d + n_);
        out.valid = true;
        out.distance_in = n_ % 2 == 1 ? d[n_ / 2] : (d[n_ / 2 - 1] + d[n_ / 2]) / 2.0;
        out.confidence = conf;
        return out;
    }

    DistanceConfig cfg_{};
    DistanceMount mount_{};
    double half_in_ = 0.0;
    int need_ = 1;
    int n_ = 0;
    hal::DistanceReading samples_[kMaxSamples]{};
    WallFix fix_{};
    WallStepState state_ = WallStepState::idle;
    char token_[48] = {};
};

}  // namespace frostbyte
