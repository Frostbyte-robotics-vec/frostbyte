#pragma once

#include <cmath>
#include <cstdint>

#include "estimation/localization.hpp"
#include "estimation/particle_filter.hpp"

// Partikelfilter an der Lokalisierung (D-22, ADR-058). Einmal je Steuertakt nach Localization::update():
//   - folgt der Bewegung der benutzten Pose (predict), auch wenn die Sensoren nur jeden n-ten Takt gelesen werden,
//   - liest in jedem every_n_cycles-ten Takt die Distanzsensoren (über die übergebene Funktion, nur dann),
//   - rückt x und y der Pose in Richtung der Schätzung (gain, höchstens max_correction_in je Korrektur).
// Das Heading bleibt bei der IMU (ADR-053); die Partikel führen es nur mit. Ein neuer Lauf (Localization::start_count) setzt
// die Wolke neu um die Startpose. Aus (enabled = false) oder Lokalisierung nicht gestartet: keine Wirkung, es wird nichts
// gelesen. Kein new, keine Ausgabe. Das Objekt nicht auf dem Stack des Steuer-Tasks anlegen (Partikel-Arrays).
namespace frostbyte {

struct MclConfig {
    bool enabled = false;
    McclParams filter{};
    int every_n_cycles = 1;         // Sensoren und Gewichten nur jeden n-ten Steuertakt (Rechenzeit, ADR-058)
    double init_sigma_xy_in = 0.0;  // Streuung der Wolke beim Start (so groß wie die erwartete Startungenauigkeit)
    double init_sigma_heading_deg = 0.0;
    double gain = 0.0;               // Anteil des Abstands zur Schätzung, der je Korrektur übernommen wird (0…1)
    double max_correction_in = 0.0;  // größte Verschiebung der Pose je Korrektur
};

constexpr bool mcl_config_valid(const MclConfig& c) {
    auto finite = [](double v) { return v == v && v - v == 0.0; };
    return mccl_params_valid(c.filter) && c.every_n_cycles >= 1 && finite(c.init_sigma_xy_in) &&
           finite(c.init_sigma_heading_deg) && finite(c.gain) && finite(c.max_correction_in) &&
           c.init_sigma_xy_in >= 0.0 && c.init_sigma_heading_deg >= 0.0 && c.gain > 0.0 && c.gain <= 1.0 &&
           c.max_correction_in > 0.0;
}

template <int N>
class MclLocalizer {
public:
    MclLocalizer(const MclConfig& c, std::uint64_t seed)
        : c_(c), active_(c.enabled && mcl_config_valid(c)), filter_(c.filter, seed) {}

    bool active() const { return active_; }
    const ParticleFilter<N>& filter() const { return filter_; }

    // read(): liefert MclReadings; wird nur in einem Takt mit Messung aufgerufen. Gibt true zurück, wenn die Pose verschoben wurde.
    template <typename Reader>
    bool step(Localization& loc, const MclMounts& mounts, double half_field_in, Reader&& read) {
        if (!active_ || !loc.started()) {
            have_run_ = false;
            return false;
        }
        if (!have_run_ || run_ != loc.start_count()) {
            filter_.init(loc.pose(), c_.init_sigma_xy_in, c_.init_sigma_heading_deg);
            last_ = loc.pose();
            run_ = loc.start_count();
            have_run_ = true;
            cycle_ = 0;
            return false;
        }
        filter_.predict(last_, loc.pose());
        last_ = loc.pose();
        if (++cycle_ < c_.every_n_cycles)
            return false;
        cycle_ = 0;
        filter_.update(read(), mounts, half_field_in);
        if (filter_.stats().used == 0)
            return false;
        double dx = (filter_.estimate().x_in - loc.pose().x_in) * c_.gain;
        double dy = (filter_.estimate().y_in - loc.pose().y_in) * c_.gain;
        const double n = std::hypot(dx, dy);
        if (!std::isfinite(n))
            return false;
        if (n > c_.max_correction_in) {
            dx *= c_.max_correction_in / n;
            dy *= c_.max_correction_in / n;
        }
        if (!loc.shift_pose(dx, dy))
            return false;
        last_ = loc.pose();  // die Korrektur ist keine Bewegung: im nächsten predict nicht noch einmal mitführen
        return true;
    }

private:
    MclConfig c_;
    bool active_;
    ParticleFilter<N> filter_;
    Pose last_{};
    unsigned run_ = 0;
    bool have_run_ = false;
    int cycle_ = 0;
};

}  // namespace frostbyte
