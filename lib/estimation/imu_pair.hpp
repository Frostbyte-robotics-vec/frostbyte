#pragma once

#include <cmath>

#include "core/units.hpp"
#include "estimation/drive_odometry.hpp"

// Zwei IMUs -> ein Heading (D-19, ADR-054). Sitzt vor der FallbackOdometry: die bekommt ein Heading und ein Gültig-Flag wie
// von einer IMU und prüft es weiter wie bisher. Solange beide IMUs gut sind, ist das Heading ihr Mittelwert; fällt eine aus
// (ungültig, Sprung, eingefroren) oder laufen sie weiter als disagree_deg auseinander, geht es endgültig (bis reset) mit
// der anderen weiter. Erst ungültig sind beide weg; dann schaltet die FallbackOdometry darunter um (ODO:FALLBACK:IMU).
//
// Das Heading wird aus Zuwächsen fortgeschrieben (Nullpunkt beim Reset = IMU 1). So springt es beim Umschalten nicht, und
// ein Fehlertakt einer IMU geht nicht halb in das Heading ein (sonst sähe die FallbackOdometry einen halben Sprung bzw. eine
// halb so schnelle Drehung und fiele selbst zurück). Solange beide gut sind, ist die Summe der Zuwächse der Mittelwert
// (Umbruch bei ±180° egal, jeder Zuwachs ist schon gewickelt).
//
// Erkennung je IMU: ein eigener Wächter (DriveOdometry mit denselben Schwellen wie die Odometrie) gegen die Antriebsencoder;
// sein Verdachtstakt (eingefroren?) nimmt diese IMU schon aus dem Mittel. Widerspruch: welche IMU plausibel ist, entscheidet
// die Drehung seit dem letzten Takt, in dem beide noch einig waren (|Abstand| <= disagree_deg / 2, "Anker"), verglichen mit
// der Drehung aus den Antriebsencodern seit demselben Takt. Die Tracking-Räder taugen dafür nicht (nur ein Parallelrad; das
// Querrad mischt Drehung und Seitenschlupf). Seit dem Anker statt seit dem Reset, weil die Encoder-Drehung über ein Match
// durch Schlupf und Skalierungsfehler weiter wegläuft als die Schwelle. Gleichstand: IMU 1 bleibt.
// Kein new, keine Ausgabe: läuft im Steuer-Task.
namespace frostbyte {

struct ImuPairParams {
    DriveOdometryParams
        watch{};                // Wächter je IMU: Spurbreite und Schwellen wie die Odometrie (config/: odometry.drive)
    double disagree_deg = 0.0;  // Abstand der IMUs (Einbau-Nullpunkt herausgerechnet), ab dem eine ausscheidet
};

enum class ImuPairReason {
    none,
    imu1_invalid,
    imu1_jump,
    imu1_frozen,
    imu1_drift,  // Widerspruch, IMU 1 passt schlechter zu den Encodern
    imu2_invalid,
    imu2_jump,
    imu2_frozen,
    imu2_drift
};

// Token der Spalte `event` (docs/log_format.md), wenn nur noch eine IMU benutzt wird; none -> nullptr.
inline const char* imu_pair_token(ImuPairReason r) {
    switch (r) {
        case ImuPairReason::none: return nullptr;
        case ImuPairReason::imu1_invalid: return "IMU:SINGLE:IMU1_INVALID";
        case ImuPairReason::imu1_jump: return "IMU:SINGLE:IMU1_JUMP";
        case ImuPairReason::imu1_frozen: return "IMU:SINGLE:IMU1_FROZEN";
        case ImuPairReason::imu1_drift: return "IMU:SINGLE:IMU1_DRIFT";
        case ImuPairReason::imu2_invalid: return "IMU:SINGLE:IMU2_INVALID";
        case ImuPairReason::imu2_jump: return "IMU:SINGLE:IMU2_JUMP";
        case ImuPairReason::imu2_frozen: return "IMU:SINGLE:IMU2_FROZEN";
        case ImuPairReason::imu2_drift: return "IMU:SINGLE:IMU2_DRIFT";
    }
    return nullptr;
}

class ImuPair {
public:
    explicit ImuPair(const ImuPairParams& p) : p_(p), watch1_(p.watch), watch2_(p.watch) {}

    // Neuer Lauf: Bezugswerte setzen, Ausfälle aufheben. Eine ungültige IMU ist von Anfang an draußen (mit Grund), sind
    // beide ungültig, ist das Heading ungültig.
    void reset(double left_total_in, double right_total_in, double h1_deg, bool h1_valid, double h2_deg,
               bool h2_valid) {
        const bool ok1 = finite(h1_deg, h1_valid);
        const bool ok2 = finite(h2_deg, h2_valid);
        use1_ = ok1;
        use2_ = ok2;
        reason_ = ok1 && !ok2   ? ImuPairReason::imu2_invalid
                  : !ok1 && ok2 ? ImuPairReason::imu1_invalid
                                : ImuPairReason::none;
        last1_ = ok1 ? h1_deg : 0.0;
        last2_ = ok2 ? h2_deg : 0.0;
        heading_deg_ = ok1 ? h1_deg : (ok2 ? h2_deg : 0.0);
        valid_ = ok1 || ok2;
        offset_deg_ = ok1 && ok2 ? wrap_deg(h2_deg - h1_deg) : 0.0;
        const Pose zero{};
        watch1_.reset(zero, left_total_in, right_total_in, last1_);
        watch2_.reset(zero, left_total_in, right_total_in, last2_);
        last_left_in_ = left_total_in;
        last_right_in_ = right_total_in;
        encoder_deg_ = 0.0;
        set_anchor();
    }

    // Einmal je Steuertakt mit den Rohwerten (schon im Feldsinn, gegen den Uhrzeigersinn positiv).
    void update(double left_total_in, double right_total_in, double h1_deg, bool h1_valid, double h2_deg,
                bool h2_valid) {
        encoder_deg_ +=
            rad_to_deg(((right_total_in - last_right_in_) - (left_total_in - last_left_in_)) / p_.watch.track_width_in);
        last_left_in_ = left_total_in;
        last_right_in_ = right_total_in;
        const bool ok1 = finite(h1_deg, h1_valid);
        const bool ok2 = finite(h2_deg, h2_valid);
        const double d1 = ok1 ? wrap_deg(h1_deg - last1_) : 0.0;
        const double d2 = ok2 ? wrap_deg(h2_deg - last2_) : 0.0;

        if (use1_ && use2_) {
            watch1_.update(left_total_in, right_total_in, h1_deg, ok1);
            watch2_.update(left_total_in, right_total_in, h2_deg, ok2);
            const bool bad1 = watch1_.degraded();
            const bool bad2 = watch2_.degraded();
            if (bad1 && bad2)
                use1_ = use2_ = false;  // beide im selben Takt: kein IMU:SINGLE, das Token der Odometrie reicht
            else if (bad1)
                drop(1, reason_of(watch1_.fallback_reason(), 1));
            else if (bad2)
                drop(2, reason_of(watch2_.fallback_reason(), 2));
        }

        double inc = 0.0;
        if (use1_ && use2_) {
            const bool s1 = watch1_.imu_suspect();
            const bool s2 = watch2_.imu_suspect();
            if (!s1 && !s2) {
                const double gap = wrap_deg((h2_deg - offset_deg_) - h1_deg);
                if (std::fabs(gap) > p_.disagree_deg)
                    drop_less_plausible(h1_deg, h2_deg);
                else if (std::fabs(gap) <= p_.disagree_deg / 2.0)
                    anchor(h1_deg, h2_deg);
            }
            if (use1_ && use2_)
                inc = s1 == s2 ? (d1 + d2) / 2.0 : (s1 ? d2 : d1);
            else
                inc = use1_ ? d1 : d2;
        } else if (use1_) {
            inc = d1;
        } else if (use2_) {
            inc = d2;
        }

        valid_ = (use1_ && ok1) || (use2_ && ok2);
        if (valid_)
            heading_deg_ = wrap_deg(heading_deg_ + inc);
        if (ok1)
            last1_ = h1_deg;
        if (ok2)
            last2_ = h2_deg;
    }

    // Heading für die Odometrie; nur mit valid() gültig.
    double heading_deg() const { return heading_deg_; }
    bool valid() const { return valid_; }
    // Nur noch eine IMU (oder keine) im Einsatz.
    bool single() const { return !(use1_ && use2_); }
    // Grund, warum die erste IMU ausgeschieden ist; none, solange beide benutzt werden (oder beide im selben Takt ausfielen).
    ImuPairReason reason() const { return reason_; }

private:
    static bool finite(double v, bool valid) { return valid && std::isfinite(v); }

    static ImuPairReason reason_of(FallbackReason r, int imu) {
        switch (r) {
            case FallbackReason::imu_invalid:
                return imu == 1 ? ImuPairReason::imu1_invalid : ImuPairReason::imu2_invalid;
            case FallbackReason::imu_jump: return imu == 1 ? ImuPairReason::imu1_jump : ImuPairReason::imu2_jump;
            case FallbackReason::imu_frozen: return imu == 1 ? ImuPairReason::imu1_frozen : ImuPairReason::imu2_frozen;
            case FallbackReason::none: break;
        }
        return ImuPairReason::none;
    }

    // Eine der beiden IMUs scheidet aus (nur aus dem Zustand "beide"); die andere bleibt bis reset allein.
    void drop(int imu, ImuPairReason why) {
        (imu == 1 ? use1_ : use2_) = false;
        reason_ = why;
    }

    void drop_less_plausible(double h1_deg, double h2_deg) {
        const double rot_enc = encoder_deg_ - anchor_enc_deg_;
        const double err1 = std::fabs(wrap_deg(wrap_deg(h1_deg - anchor1_deg_) - rot_enc));
        const double err2 = std::fabs(wrap_deg(wrap_deg(h2_deg - anchor2_deg_) - rot_enc));
        if (err2 < err1)
            drop(1, ImuPairReason::imu1_drift);
        else
            drop(2, ImuPairReason::imu2_drift);
    }

    void anchor(double h1_deg, double h2_deg) {
        anchor1_deg_ = h1_deg;
        anchor2_deg_ = h2_deg;
        anchor_enc_deg_ = encoder_deg_;
    }
    void set_anchor() { anchor(last1_, last2_); }

    ImuPairParams p_;
    DriveOdometry watch1_;
    DriveOdometry watch2_;
    bool use1_ = true;
    bool use2_ = true;
    bool valid_ = true;
    ImuPairReason reason_ = ImuPairReason::none;
    double heading_deg_ = 0.0;
    double offset_deg_ = 0.0;
    double last1_ = 0.0;
    double last2_ = 0.0;
    double last_left_in_ = 0.0;
    double last_right_in_ = 0.0;
    double encoder_deg_ = 0.0;
    double anchor1_deg_ = 0.0;
    double anchor2_deg_ = 0.0;
    double anchor_enc_deg_ = 0.0;
};

}  // namespace frostbyte
