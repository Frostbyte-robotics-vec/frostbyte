#pragma once

#include <array>
#include <cmath>
#include <cstdint>
#include <limits>

#include "core/rng.hpp"
#include "core/units.hpp"
#include "estimation/pose.hpp"
#include "estimation/wall_reset.hpp"
#include "hal/interface/distance.hpp"

// Partikelfilter (MCL) aus Odometrie und Distanzsensoren (D-22, ADR-058). Reine Rechnung in lib/: festes Array (N zur
// Übersetzungszeit), kein new, keine Ausgabe, eigener Zufall (core/rng.hpp). Der Filter schätzt die Pose im Feldsystem
// (Zoll, Grad, 0° = +x); die Wände sind Linien bei ±half_field_in wie in wall_reset.hpp.
//
// Ablauf je Steuertakt: predict(vorher, nachher) bewegt alle Partikel um die Odometrie-Bewegung des Takts (im Roboterrahmen,
// mit Rauschen); update(Messungen) gewichtet jeden Partikel gegen den erwarteten Strahl jedes Sensors und zieht bei Bedarf neu
// (systematisch, ein Zufallswert je Aufruf). estimate() ist der gewichtete Mittelwert (Heading zirkulär).
//
// Sensoren, die nicht zählen (in stats().rejected): ungültig, unsicher, außerhalb der Reichweite, oder "verdeckt" = kürzer,
// als es für irgendeinen Partikel sein dürfte (kürzester erwarteter Wert minus Spielraum). Das ist bewusst gegen die ganze
// Wolke geprüft und nicht gegen die Schätzung: mit einer falschen Startpose wäre sonst jeder gute Messwert "verdeckt".
// Sensoren ohne endliche Einbaulage gelten als nicht verbaut (weder used noch rejected).
//
// Der Filter liegt nicht auf dem Stack des Steuer-Tasks (N Partikel × 6 Werte): als static/global anlegen.
namespace frostbyte {

struct McclParams {
    double sigma_range_in = 0.0;       // Streuung der Distanzmessung (Messmodell)
    double outlier_fraction = 0.0;     // Anteil Ausreißer im Messmodell (0…1); hält Gewichte von Null weg
    double min_range_in = 0.0;         // kürzere Messwerte zählen nicht
    double max_range_in = 0.0;         // längere ebenso
    int min_confidence = 0;            // Konfidenz darunter = unsicher (nur, wenn das Gerät eine liefert)
    double occlusion_margin_in = 0.0;  // Messwert kürzer als (kürzester erwarteter Wert - dies) = verdeckt
    double motion_xy_per_in = 0.0;     // Streuung der Position je gefahrenem Zoll
    double motion_xy_floor_in = 0.0;   // Streuung der Position je Takt, auch im Stand (hält die Wolke lebendig)
    double motion_heading_deg = 0.0;   // Streuung des Headings je Takt
    double resample_n_eff = 0.0;       // neu ziehen, wenn n_eff kleiner als dieser Anteil von N wird (0…1)
};

constexpr bool mccl_params_valid(const McclParams& p) {
    auto finite = [](double v) { return v == v && v - v == 0.0; };
    return finite(p.sigma_range_in) && finite(p.outlier_fraction) && finite(p.min_range_in) && finite(p.max_range_in) &&
           finite(p.occlusion_margin_in) && finite(p.motion_xy_per_in) && finite(p.motion_xy_floor_in) &&
           finite(p.motion_heading_deg) && finite(p.resample_n_eff) && p.sigma_range_in > 0.0 &&
           p.outlier_fraction >= 0.0 && p.outlier_fraction < 1.0 && p.min_range_in >= 0.0 &&
           p.max_range_in > p.min_range_in && p.min_confidence >= 0 && p.min_confidence <= 63 &&
           p.occlusion_margin_in >= 0.0 && p.motion_xy_per_in >= 0.0 && p.motion_xy_floor_in >= 0.0 &&
           p.motion_heading_deg >= 0.0 && p.resample_n_eff > 0.0 && p.resample_n_eff <= 1.0;
}

using MclMounts = std::array<DistanceMount, kDistanceSides>;
using MclReadings = std::array<hal::DistanceReading, kDistanceSides>;

struct MclStats {
    int used = 0;        // Sensoren, die im letzten update() gewichtet haben
    int rejected = 0;    // Sensoren, die verbaut, aber abgelehnt waren
    double n_eff = 0.0;  // wirksame Partikelzahl nach dem Gewichten
    bool resampled = false;
};

// Erwarteter Abstand vom Sensor bis zur nächsten Feldwand (Strahl wie in wall_fix), für eine Roboterpose (x, y, cos/sin des
// Headings). cos_o/sin_o: Blickrichtung des Sensors gegenüber der Roboter-Vorwärtsrichtung (einmal je Sensor gerechnet,
// nicht je Partikel). Unendlich, wenn der Sensor laut Pose außerhalb des Felds liegt.
inline double expected_wall_range(double x_in, double y_in, double cos_h, double sin_h, const DistanceMount& m,
                                  double cos_o, double sin_o, double half_field_in) {
    const double sx = x_in + cos_h * m.x_in - sin_h * m.y_in;
    const double sy = y_in + sin_h * m.x_in + cos_h * m.y_in;
    const double c = cos_h * cos_o - sin_h * sin_o;
    const double s = sin_h * cos_o + cos_h * sin_o;
    constexpr double eps = 1e-9;
    const double inf = std::numeric_limits<double>::infinity();
    double best = inf;
    const double t[4] = {c > eps ? (half_field_in - sx) / c : inf, c < -eps ? (-half_field_in - sx) / c : inf,
                         s > eps ? (half_field_in - sy) / s : inf, s < -eps ? (-half_field_in - sy) / s : inf};
    for (double v : t)
        if (v >= 0.0 && v < best)
            best = v;
    return best;
}

template <int N>
class ParticleFilter {
    static_assert(N >= 2, "mindestens zwei Partikel");

public:
    ParticleFilter(const McclParams& p, std::uint64_t seed) : p_(p), rng_(seed) { init(Pose{}, 0.0, 0.0); }

    // Wolke um pose, Streuung sigma_xy_in (Position) und sigma_heading_deg; alle Gewichte gleich.
    void init(const Pose& pose, double sigma_xy_in, double sigma_heading_deg) {
        for (Particle& q : a_) {
            q.x = pose.x_in + sigma_xy_in * rng_.gaussian();
            q.y = pose.y_in + sigma_xy_in * rng_.gaussian();
            set_heading(q, pose.heading_deg + sigma_heading_deg * rng_.gaussian());
            q.w = 1.0 / N;
        }
        stats_ = MclStats{};
        compute_estimate();
    }

    // Bewegung eines Takts aus der Odometrie (Pose vorher/nachher). Nicht endliche Werte: nichts geschieht.
    void predict(const Pose& before, const Pose& after) {
        if (!std::isfinite(before.x_in) || !std::isfinite(before.y_in) || !std::isfinite(before.heading_deg) ||
            !std::isfinite(after.x_in) || !std::isfinite(after.y_in) || !std::isfinite(after.heading_deg))
            return;
        const double dxf = after.x_in - before.x_in;
        const double dyf = after.y_in - before.y_in;
        const double hb = deg_to_rad(before.heading_deg);
        const double fx = std::cos(hb) * dxf + std::sin(hb) * dyf;  // im Roboterrahmen am Takt-Anfang
        const double fy = -std::sin(hb) * dxf + std::cos(hb) * dyf;
        const double dth = wrap_deg(after.heading_deg - before.heading_deg);
        const double sigma_xy = p_.motion_xy_floor_in + p_.motion_xy_per_in * std::hypot(fx, fy);
        for (Particle& q : a_) {
            q.x += q.c * fx - q.s * fy + sigma_xy * rng_.gaussian();
            q.y += q.s * fx + q.c * fy + sigma_xy * rng_.gaussian();
            set_heading(q, q.h + dth + p_.motion_heading_deg * rng_.gaussian());
        }
        compute_estimate();
    }

    // Messungen eines Takts (Reihenfolge wie DistanceSide) gegen die Wände bei ±half_field_in.
    void update(const MclReadings& r, const MclMounts& mounts, double half_field_in) {
        stats_.used = 0;
        stats_.rejected = 0;
        stats_.resampled = false;
        if (!std::isfinite(half_field_in) || half_field_in <= 0.0)
            return;
        for (int i = 0; i < kDistanceSides; ++i) {
            const DistanceMount& m = mounts[i];
            if (!distance_mount_valid(m))
                continue;  // nicht verbaut
            if (!usable(r[i])) {
                ++stats_.rejected;
                continue;
            }
            const double o = deg_to_rad(m.heading_offset_deg);
            const double co = std::cos(o), so = std::sin(o);
            double e_min = std::numeric_limits<double>::infinity();
            for (int k = 0; k < N; ++k) {
                const Particle& q = a_[k];
                exp_[k] = expected_wall_range(q.x, q.y, q.c, q.s, m, co, so, half_field_in);
                e_min = std::fmin(e_min, exp_[k]);
            }
            if (r[i].distance_in < e_min - p_.occlusion_margin_in) {
                ++stats_.rejected;
                continue;
            }
            const double inv_sigma = 1.0 / p_.sigma_range_in;
            for (int k = 0; k < N; ++k) {
                const double z = (r[i].distance_in - exp_[k]) * inv_sigma;
                const double like = std::isfinite(z)
                                        ? (1.0 - p_.outlier_fraction) * std::exp(-0.5 * z * z) + p_.outlier_fraction
                                        : p_.outlier_fraction;
                a_[k].w *= like;
            }
            normalize();  // je Sensor: kein Unterlauf, auch nicht bei vier Sensoren und lange schlechten Werten
            ++stats_.used;
        }
        if (stats_.used == 0)
            return;
        double sq = 0.0;
        for (const Particle& q : a_)
            sq += q.w * q.w;
        stats_.n_eff = sq > 0.0 ? 1.0 / sq : 0.0;
        if (stats_.n_eff < p_.resample_n_eff * N)
            resample();
        compute_estimate();
    }

    const Pose& estimate() const { return est_; }
    const MclStats& stats() const { return stats_; }
    // Streuung der Wolke um die Schätzung (Zoll); klein = sicher.
    double spread_in() const { return spread_in_; }

private:
    struct Particle {
        double x = 0.0, y = 0.0, h = 0.0;  // Pose (Zoll, Grad)
        double c = 1.0, s = 0.0;           // cos/sin(h), einmal je Heading-Änderung gerechnet
        double w = 0.0;
    };

    static void set_heading(Particle& q, double h_deg) {
        q.h = wrap_deg(h_deg);
        const double r = deg_to_rad(q.h);
        q.c = std::cos(r);
        q.s = std::sin(r);
    }

    bool usable(const hal::DistanceReading& r) const {
        if (!r.valid || !std::isfinite(r.distance_in))
            return false;
        if (r.confidence >= 0 && r.confidence < p_.min_confidence)
            return false;
        return r.distance_in >= p_.min_range_in && r.distance_in <= p_.max_range_in;
    }

    void normalize() {
        double sum = 0.0;
        for (const Particle& q : a_)
            sum += q.w;
        if (!(sum > 0.0) || !std::isfinite(sum)) {
            for (Particle& q : a_)
                q.w = 1.0 / N;
            return;
        }
        const double inv = 1.0 / sum;
        for (Particle& q : a_)
            q.w *= inv;
    }

    // Systematisches Ziehen: ein Zufallswert, N gleich verteilte Schritte durch die kumulierten Gewichte.
    void resample() {
        const double step = 1.0 / N;
        double u = rng_.uniform() * step;
        double cum = a_[0].w;
        int src = 0;
        for (int k = 0; k < N; ++k) {
            while (u > cum && src < N - 1)
                cum += a_[++src].w;
            b_[k] = a_[src];
            b_[k].w = step;
            u += step;
        }
        a_ = b_;
        stats_.resampled = true;
    }

    void compute_estimate() {
        double sx = 0.0, sy = 0.0, sc = 0.0, ss = 0.0, wsum = 0.0;
        for (const Particle& q : a_) {
            sx += q.w * q.x;
            sy += q.w * q.y;
            sc += q.w * q.c;
            ss += q.w * q.s;
            wsum += q.w;
        }
        if (!(wsum > 0.0))
            return;
        est_.x_in = sx / wsum;
        est_.y_in = sy / wsum;
        est_.heading_deg = (sc == 0.0 && ss == 0.0) ? est_.heading_deg : rad_to_deg(std::atan2(ss, sc));
        double v = 0.0;
        for (const Particle& q : a_)
            v += q.w * ((q.x - est_.x_in) * (q.x - est_.x_in) + (q.y - est_.y_in) * (q.y - est_.y_in));
        spread_in_ = std::sqrt(v / wsum);
    }

    McclParams p_;
    Rng rng_;
    std::array<Particle, N> a_{};
    std::array<Particle, N> b_{};
    std::array<double, N> exp_{};
    Pose est_{};
    double spread_in_ = 0.0;
    MclStats stats_{};
};

}  // namespace frostbyte
