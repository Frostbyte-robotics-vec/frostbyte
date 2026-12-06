#pragma once

#include <cmath>

#include "core/units.hpp"
#include "estimation/wheel_check.hpp"

// Zwei Parallelräder -> ein virtuelles Parallelrad (D-28, ADR-057). Sitzt vor der FallbackOdometry; die rechnet mit einem
// Parallelrad bei y_mid = (y1 + y2) / 2 und prüft es weiter wie bisher. Ein Rad bei y misst fwd − dθ·y; der Mittelwert beider
// Räder ist genau das, was ein Rad bei y_mid misst. Solange beide gut sind, braucht das Paar also keine Drehung.
//
// Je Rad die Prüfung aus wheel_check.hpp gegen die Antriebsencoder (Erwartung fwd_enc − dθ_enc·y). Ungültig, Sprung, eingefroren
// -> das Rad scheidet endgültig aus (bis reset), es geht mit dem anderen weiter: Zuwachs d_k + dθ·(y_k − y_mid). Verdachtstakte
// (Rad steht, Encoder fahren) nehmen das Rad schon aus dem Mittel; sonst sähe die Odometrie darunter die halbe Strecke. dθ für
// das einzelne Rad: IMU, außer sie weicht in diesem Takt um mehr als jump_deg von den Encodern ab (dann die Encoder; in diesem
// Takt löst darunter ODO:FALLBACK:IMU aus, und ein IMU-Sprung soll nicht als Radsprung erscheinen).
// Sind beide Räder weg, ist die Summe ungültig: die FallbackOdometry fällt wie bisher auf die Antriebsencoder zurück.
// Kein new, keine Ausgabe: läuft im Steuer-Task.
namespace frostbyte {

struct ParallelPairParams {
    double y1_in = 0.0;           // Lage Parallelrad 1 (links positiv), vom Drehmittelpunkt
    double y2_in = 0.0;           // Lage Parallelrad 2
    double track_width_in = 0.0;  // wirksame Spurbreite (Encoder-Drehung)
    double jump_deg = 0.0;        // IMU gegen Encoder je Takt (wie DriveOdometryParams::jump_deg)
    double jump_in = 0.0;         // Radprüfung wie FallbackOdometryParams
    double still_wheel_in = 0.0;
    double still_drive_in = 0.0;
    int still_cycles = 1;
};

enum class ParallelPairReason {
    none,
    parallel1_invalid,
    parallel1_jump,
    parallel1_stall,
    parallel2_invalid,
    parallel2_jump,
    parallel2_stall
};

// Token der Spalte `event` (docs/log_format.md), wenn nur noch ein Parallelrad benutzt wird; none -> nullptr.
inline const char* parallel_pair_token(ParallelPairReason r) {
    switch (r) {
        case ParallelPairReason::none: return nullptr;
        case ParallelPairReason::parallel1_invalid: return "ODO:SINGLE:PARALLEL1_INVALID";
        case ParallelPairReason::parallel1_jump: return "ODO:SINGLE:PARALLEL1_JUMP";
        case ParallelPairReason::parallel1_stall: return "ODO:SINGLE:PARALLEL1_STALL";
        case ParallelPairReason::parallel2_invalid: return "ODO:SINGLE:PARALLEL2_INVALID";
        case ParallelPairReason::parallel2_jump: return "ODO:SINGLE:PARALLEL2_JUMP";
        case ParallelPairReason::parallel2_stall: return "ODO:SINGLE:PARALLEL2_STALL";
    }
    return nullptr;
}

class ParallelPair {
public:
    explicit ParallelPair(const ParallelPairParams& p) : p_(p) {}

    double y_mid_in() const { return (p_.y1_in + p_.y2_in) / 2.0; }

    // Neuer Lauf: Summe auf 0, Bezugswerte setzen, Ausfälle aufheben. Ein ungültiges Rad ist von Anfang an draußen (mit Grund).
    void reset(double p1_in, bool p1_valid, double p2_in, bool p2_valid, double left_in, double right_in,
               double imu_deg) {
        const bool ok1 = finite(p1_in, p1_valid);
        const bool ok2 = finite(p2_in, p2_valid);
        use1_ = ok1;
        use2_ = ok2;
        reason_ = ok1 && !ok2   ? ParallelPairReason::parallel2_invalid
                  : !ok1 && ok2 ? ParallelPairReason::parallel1_invalid
                                : ParallelPairReason::none;
        last1_ = ok1 ? p1_in : 0.0;
        last2_ = ok2 ? p2_in : 0.0;
        last_left_ = left_in;
        last_right_ = right_in;
        last_imu_ = imu_deg;
        total_ = 0.0;
        valid_ = ok1 || ok2;
        still1_ = still2_ = 0;
    }

    // Einmal je Steuertakt: Wegsummen beider Räder, Antriebsencoder (gültig gehalten) und IMU.
    void update(double p1_in, bool p1_valid, double p2_in, bool p2_valid, double left_in, double right_in,
                double imu_deg, bool imu_valid) {
        const double dl = left_in - last_left_;
        const double dr = right_in - last_right_;
        last_left_ = left_in;
        last_right_ = right_in;
        const double fwd_enc = (dl + dr) / 2.0;
        const double th_enc = (dr - dl) / p_.track_width_in;
        double th = th_enc;
        const bool imu_ok = imu_valid && std::isfinite(imu_deg);
        if (imu_ok) {
            const double th_imu = deg_to_rad(wrap_deg(imu_deg - last_imu_));
            if (std::fabs(rad_to_deg(th_imu - th_enc)) <= p_.jump_deg)
                th = th_imu;
            last_imu_ = imu_deg;
        }

        const bool ok1 = finite(p1_in, p1_valid);
        const bool ok2 = finite(p2_in, p2_valid);
        const double d1 = ok1 ? p1_in - last1_ : 0.0;
        const double d2 = ok2 ? p2_in - last2_ : 0.0;
        const double ym = y_mid_in();

        bool s1 = false, s2 = false;
        if (use1_ && use2_) {
            const WheelCheckParams wp{p_.jump_in, p_.still_wheel_in, p_.still_drive_in, p_.still_cycles};
            const WheelVerdict v1 = check_wheel(ok1, d1, fwd_enc - th_enc * p_.y1_in, wp, still1_);
            const WheelVerdict v2 = check_wheel(ok2, d2, fwd_enc - th_enc * p_.y2_in, wp, still2_);
            const bool bad1 = v1 == WheelVerdict::invalid || v1 == WheelVerdict::jump || v1 == WheelVerdict::stall;
            const bool bad2 = v2 == WheelVerdict::invalid || v2 == WheelVerdict::jump || v2 == WheelVerdict::stall;
            if (bad1 && bad2) {
                use1_ = use2_ = false;  // beide im selben Takt: kein ODO:SINGLE, darunter meldet die Odometrie
            } else if (bad1) {
                use1_ = false;
                reason_ = reason_of(v1, 1);
            } else if (bad2) {
                use2_ = false;
                reason_ = reason_of(v2, 2);
            }
            s1 = v1 == WheelVerdict::suspect;
            s2 = v2 == WheelVerdict::suspect;
        }

        double inc = 0.0;
        if (use1_ && use2_)
            inc = s1 == s2 ? (d1 + d2) / 2.0 : (s1 ? d2 + th * (p_.y2_in - ym) : d1 + th * (p_.y1_in - ym));
        else if (use1_)
            inc = d1 + th * (p_.y1_in - ym);
        else if (use2_)
            inc = d2 + th * (p_.y2_in - ym);

        valid_ = (use1_ && ok1) || (use2_ && ok2);
        if (valid_)
            total_ += inc;
        if (ok1)
            last1_ = p1_in;
        if (ok2)
            last2_ = p2_in;
    }

    // Wegsumme des virtuellen Rads bei y_mid; nur mit valid() gültig.
    double total_in() const { return total_; }
    bool valid() const { return valid_; }
    bool single() const { return !(use1_ && use2_); }
    // Grund, warum das erste Rad ausgeschieden ist; none, solange beide benutzt werden (oder beide im selben Takt ausfielen).
    ParallelPairReason reason() const { return reason_; }

private:
    static bool finite(double v, bool valid) { return valid && std::isfinite(v); }
    static ParallelPairReason reason_of(WheelVerdict v, int wheel) {
        if (v == WheelVerdict::invalid)
            return wheel == 1 ? ParallelPairReason::parallel1_invalid : ParallelPairReason::parallel2_invalid;
        if (v == WheelVerdict::jump)
            return wheel == 1 ? ParallelPairReason::parallel1_jump : ParallelPairReason::parallel2_jump;
        return wheel == 1 ? ParallelPairReason::parallel1_stall : ParallelPairReason::parallel2_stall;
    }

    ParallelPairParams p_;
    bool use1_ = true;
    bool use2_ = true;
    bool valid_ = true;
    ParallelPairReason reason_ = ParallelPairReason::none;
    double last1_ = 0.0;
    double last2_ = 0.0;
    double last_left_ = 0.0;
    double last_right_ = 0.0;
    double last_imu_ = 0.0;
    double total_ = 0.0;
    int still1_ = 0;
    int still2_ = 0;
};

}  // namespace frostbyte
