#pragma once

#include <cmath>

#include "core/units.hpp"
#include "estimation/pose.hpp"

// GPS-Fusion (D-04, ADR-016): zieht die Odometrie-Pose langsam zur GPS-Messung. Die Odometrie bleibt unverändert; die
// Fusion hält nur eine Korrektur (Versatz in Position und Heading), die auf jede Odometrie-Pose addiert wird.
// Das GPS-Sensor-Heading und die Einheiten müssen schon stimmen, bevor die Werte hier ankommen (HAL/config, TODO(HW)).
namespace frostbyte {

struct GpsReading {
    bool valid = false;  // false: in diesem Takt keine Messung (oder Aussetzer)
    double x_in = 0.0;
    double y_in = 0.0;
    double heading_deg = 0.0;
    double error_in = 0.0;  // vom Sensor gemeldete Güte (1 Sigma, Zoll); kleiner ist besser
};

struct GpsFusionParams {
    double max_error_in;    // gemeldete Güte schlechter als das: Messung verwerfen
    double max_speed_in_s;  // schnellere Fahrt: GPS verwerfen (Messung hinkt hinterher)
    double gate_in;         // weiter als das von der aktuellen Schätzung: Ausreißer verwerfen
    double position_gain;   // Anteil der Abweichung, der je angenommener Messung korrigiert wird (0..1)
    double heading_gain;    // dasselbe fürs Heading; 0 = Heading nur aus der Odometrie
    int resync_samples;     // so viele Ausreißer in Folge: die Odometrie ist verrutscht, GPS gilt wieder
};

enum class GpsResult { no_data, bad_quality, too_fast, outlier, accepted };

class GpsFusion {
public:
    explicit GpsFusion(const GpsFusionParams& p) : p_(p) {}

    // Löscht die Korrektur (neues Match, oder nach reset() der Odometrie).
    void reset() {
        dx_in_ = dy_in_ = dheading_deg_ = 0.0;
        result_ = GpsResult::no_data;
        outlier_count_ = 0;
        pose_ = Pose{};
    }

    // Einmal je Steuertakt mit der Odometrie-Pose, der GPS-Messung dieses Takts (valid = false, wenn keine) und der
    // aktuellen Fahrgeschwindigkeit aus der Odometrie (Zoll/s).
    const Pose& update(const Pose& odo, const GpsReading& gps, double speed_in_s) {
        result_ = classify(odo, gps, speed_in_s);
        if (result_ == GpsResult::outlier && ++outlier_count_ >= p_.resync_samples)
            result_ = GpsResult::accepted;  // lange Folge: eher ist die Odometrie verrutscht als das GPS
        else if (result_ == GpsResult::accepted)
            outlier_count_ = 0;
        if (result_ == GpsResult::accepted) {
            dx_in_ += p_.position_gain * (gps.x_in - (odo.x_in + dx_in_));
            dy_in_ += p_.position_gain * (gps.y_in - (odo.y_in + dy_in_));
            dheading_deg_ += p_.heading_gain * wrap_deg(gps.heading_deg - (odo.heading_deg + dheading_deg_));
        }
        pose_ = Pose{odo.x_in + dx_in_, odo.y_in + dy_in_, wrap_deg(odo.heading_deg + dheading_deg_)};
        return pose_;
    }

    // Die Odometrie-Pose wurde außerhalb von update() versetzt (Wand-Reset, D-21): korrigierte Pose neu = Odometrie + bisherige
    // Korrektur. Ergebnis und Ausreißerzählung bleiben.
    void follow(const Pose& odo) {
        pose_ = Pose{odo.x_in + dx_in_, odo.y_in + dy_in_, wrap_deg(odo.heading_deg + dheading_deg_)};
    }

    const Pose& pose() const { return pose_; }
    GpsResult last_result() const { return result_; }

private:
    GpsResult classify(const Pose& odo, const GpsReading& gps, double speed_in_s) const {
        if (!gps.valid)
            return GpsResult::no_data;
        if (!std::isfinite(gps.x_in) || !std::isfinite(gps.y_in) || !std::isfinite(gps.heading_deg) ||
            !std::isfinite(gps.error_in) || gps.error_in > p_.max_error_in)
            return GpsResult::bad_quality;
        if (std::fabs(speed_in_s) > p_.max_speed_in_s)
            return GpsResult::too_fast;
        if (std::hypot(gps.x_in - (odo.x_in + dx_in_), gps.y_in - (odo.y_in + dy_in_)) > p_.gate_in)
            return GpsResult::outlier;
        return GpsResult::accepted;
    }

    GpsFusionParams p_;
    double dx_in_ = 0.0;
    double dy_in_ = 0.0;
    double dheading_deg_ = 0.0;
    int outlier_count_ = 0;  // Ausreißer in Folge (gültig, gut, langsam, aber außerhalb des Tors)
    GpsResult result_ = GpsResult::no_data;
    Pose pose_;
};

// Token der Spalte `event` (docs/log_format.md) für ein GPS-Ergebnis (D-20); no_data -> nullptr.
inline const char* gps_token(GpsResult r) {
    switch (r) {
        case GpsResult::no_data: return nullptr;
        case GpsResult::bad_quality: return "GPS:BAD_QUALITY";
        case GpsResult::too_fast: return "GPS:TOO_FAST";
        case GpsResult::outlier: return "GPS:OUTLIER";
        case GpsResult::accepted: return "GPS:ACCEPTED";
    }
    return nullptr;
}

// GPS-Ergebnis fürs Log (Roboter und Simulation, D-20): ein Token, wenn sich das Ergebnis seit der zuletzt aufgezeichneten
// Zeile geändert hat. Takte ohne Messung (no_data) zählen nicht, sonst stünde bei seltenen Messungen in fast jeder Zeile ein
// Token; ein Hin und Zurück zwischen zwei Zeilen ergibt keins (das Log zeigt Zustände je Zeile, nicht jeden Takt).
class GpsEventTracker {
public:
    void observe(GpsResult r) {
        if (r != GpsResult::no_data)
            current_ = r;
    }
    const char* pending() const { return current_ != logged_ ? gps_token(current_) : nullptr; }
    // Die Zeile mit dem Token ist aufgezeichnet.
    void clear() { logged_ = current_; }
    // Neuer Lauf: das erste echte Ergebnis wird wieder gemeldet.
    void reset() { current_ = logged_ = GpsResult::no_data; }

private:
    GpsResult current_ = GpsResult::no_data;
    GpsResult logged_ = GpsResult::no_data;
};

}  // namespace frostbyte
