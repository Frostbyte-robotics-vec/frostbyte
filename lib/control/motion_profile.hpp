#pragma once

#include <cmath>

// Schicht 4: Bewegungsprofil und Vorsteuerung (D-15, ADR-017 Nachtrag D-15). Kein PROS, kein dynamischer Speicher.
// Einheiten frei (Zoll oder Grad), aber in einem Profil einheitlich: Strecke, Strecke/s, Strecke/s².
namespace frostbyte {

struct ProfileSample {
    double pos = 0.0;  // zurückgelegt seit dem Start (mit Vorzeichen der Strecke)
    double vel = 0.0;
    double acc = 0.0;
};

// Einheitenfrei: dist, v_max, a_max sind Zoll, Zoll/s, Zoll/s² (Fahren) oder Grad, Grad/s, Grad/s² (Drehen); der Aufrufer
// bleibt in einer Einheit. Deshalb ohne Suffix im Namen (F-14).
// Trapezprofil aus dem Stand in den Stand (v0 = v_end = 0). Ist die Strecke zu kurz für v_max, wird es ein Dreieck.
// sample(t) ist eine reine Funktion der Zeit seit dem Start; ab duration_s() steht es exakt auf der Strecke.
class TrapezProfile {
public:
    // false bei ungültigen Werten (Strecke nicht endlich, v_max/a_max nicht endlich oder <= 0); das Profil steht dann
    // (Dauer 0, Strecke 0).
    bool plan(double dist, double v_max, double a_max) {
        *this = TrapezProfile{};
        if (!std::isfinite(dist) || !std::isfinite(v_max) || !std::isfinite(a_max) || v_max <= 0.0 || a_max <= 0.0)
            return false;
        dist_ = dist;
        sign_ = dist < 0.0 ? -1.0 : 1.0;
        const double d = std::fabs(dist);
        a_ = a_max;
        if (d * a_max >= v_max * v_max) {  // Trapez: Beschleunigungsweg v²/2a je Seite passt hinein
            v_peak_ = v_max;
            t_acc_ = v_max / a_max;
            t_cruise_ = (d - v_max * t_acc_) / v_max;
        } else {  // Dreieck
            v_peak_ = std::sqrt(d * a_max);
            t_acc_ = v_peak_ / a_max;
            t_cruise_ = 0.0;
        }
        return true;
    }

    double duration_s() const { return 2.0 * t_acc_ + t_cruise_; }
    double peak_v() const { return v_peak_; }
    double distance() const { return dist_; }

    ProfileSample sample(double t_s) const {
        ProfileSample s;
        const double T = duration_s();
        if (!(t_s > 0.0))
            return s;
        if (t_s >= T) {
            s.pos = dist_;
            return s;
        }
        const double d_acc = 0.5 * a_ * t_acc_ * t_acc_;
        if (t_s < t_acc_) {
            s.pos = 0.5 * a_ * t_s * t_s;
            s.vel = a_ * t_s;
            s.acc = a_;
        } else if (t_s < t_acc_ + t_cruise_) {
            s.pos = d_acc + v_peak_ * (t_s - t_acc_);
            s.vel = v_peak_;
        } else {
            const double r = T - t_s;  // Restzeit
            s.pos = std::fabs(dist_) - 0.5 * a_ * r * r;
            s.vel = a_ * r;
            s.acc = -a_;
        }
        s.pos *= sign_;
        s.vel *= sign_;
        s.acc *= sign_;
        return s;
    }

private:
    double dist_ = 0.0;
    double sign_ = 1.0;
    double a_ = 0.0;
    double v_peak_ = 0.0;
    double t_acc_ = 0.0;
    double t_cruise_ = 0.0;
};

// Vorsteuerung V = kS·sgn(v) + kV·v + kA·a. In Ruhe (v = 0) wirkt kS in Richtung der Beschleunigung (Anfahren),
// bei v = 0 und a = 0 gar nicht.
struct Feedforward {
    double ks_v = 0.0;
    double kv_v_per_unit_s = 0.0;
    double ka_v_per_unit_s2 = 0.0;

    double volts(double vel, double acc) const {
        const double dir = vel != 0.0 ? vel : acc;
        const double ks = dir > 0.0 ? ks_v : (dir < 0.0 ? -ks_v : 0.0);
        return ks + kv_v_per_unit_s * vel + ka_v_per_unit_s2 * acc;
    }
};

}  // namespace frostbyte
