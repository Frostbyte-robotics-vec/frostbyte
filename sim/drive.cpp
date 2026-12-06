#include "sim/drive.hpp"

#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace frostbyte::sim {

namespace {

constexpr double pi = 3.14159265358979323846;

double number(const Json& obj, const char* key, const std::string& where, bool allow_zero) {
    const double v = obj.at(key).as_number();
    if (v < 0.0 || (!allow_zero && v == 0.0))
        throw std::runtime_error("sim_params " + where + "." + key +
                                 (allow_zero ? " darf nicht negativ sein" : " muss positiv sein"));
    return v;
}

double sign(double v) { return v > 0.0 ? 1.0 : (v < 0.0 ? -1.0 : 0.0); }

// SIM-53: Schrubben am Rad. Rollt die Seite, wirkt die Gegenspannung voll. Steht sie, verringert sie nur eine Spannung
// in Gegenrichtung (bis 0), treibt das Rad aber nie allein an (Schwenkdrehung: das innere Rad bleibt stehen).
double scrubbed(double v_in_s, double volts_V, double scrub_V) {
    if (v_in_s != 0.0)
        return volts_V + scrub_V;
    if (volts_V * scrub_V < 0.0)
        return sign(volts_V) * std::max(0.0, std::abs(volts_V) - std::abs(scrub_V));
    return volts_V;
}

// Grad in (-180, 180].
double wrap_deg(double deg) {
    double w = std::remainder(deg, 360.0);
    if (w <= -180.0)
        w += 360.0;
    return w;
}

}  // namespace

DriveParams load_drive_params(const Json& params, const std::string& robot) {
    const Json& r = params.at("roboter").at(robot);
    const Json& a = r.at("antrieb");
    const std::string where = "roboter." + robot;
    DriveParams p;
    p.kS_V = number(a, "kS_V", where + ".antrieb", true);
    p.kV_V_per_in_s = number(a, "kV_V_per_in_s", where + ".antrieb", false);
    p.kA_V_per_in_s2 = number(a, "kA_V_per_in_s2", where + ".antrieb", false);
    p.spurbreite_in = number(a, "spurbreite_in", where + ".antrieb", false);
    p.mu = number(a, "mu", where + ".antrieb", false);
    p.motor_max_V = number(a, "motor_max_V", where + ".antrieb", false);
    p.akku_V = number(r.at("akku"), "spannung_V", where + ".akku", false);
    p.g_in_s2 = number(params.at("welt"), "g_in_s2", "welt", false);
    if (const Json* b = r.find("bremse")) {  // D-16, optional
        if (b->find("coast_kv_anteil"))
            p.coast_kv_anteil = number(*b, "coast_kv_anteil", where + ".bremse", true);
        if (b->find("hold_a_in_s2"))
            p.hold_a_in_s2 = number(*b, "hold_a_in_s2", where + ".bremse", false);
    }
    return p;
}

DriveModel::DriveModel(const DriveParams& p, const Pose& start)
    : p_(p), x_in_(start.x_in), y_in_(start.y_in), h_deg_(wrap_deg(start.h_deg)) {}

void DriveModel::step_side(Side& s, double volts_V, double dt_s) const {
    const double v_in_s = s.v_in_s;
    if (v_in_s == 0.0 && std::abs(volts_V) <= p_.kS_V)
        return;  // Haftreibung haelt
    const double dir = v_in_s != 0.0 ? sign(v_in_s) : sign(volts_V);
    const double a_kennlinie_in_s2 = (volts_V - p_.kS_V * dir - p_.kV_V_per_in_s * v_in_s) / p_.kA_V_per_in_s2;
    const double a_max_in_s2 = p_.mu * p_.g_in_s2;  // mehr gibt die Haftung der Raeder nicht her (Schlupf)
    double v_next_in_s = v_in_s + std::clamp(a_kennlinie_in_s2, -a_max_in_s2, a_max_in_s2) * dt_s;
    if (v_in_s != 0.0 && v_next_in_s * v_in_s < 0.0)
        v_next_in_s = 0.0;  // Vorzeichenwechsel: Reibung haelt an, kein Flattern um null
    s.v_in_s = v_next_in_s;
    s.dist_in += v_next_in_s * dt_s;
}

void DriveModel::brake_side(Side& s, ::frostbyte::DriveBrake mode, double dt_s, double scrub_V) const {
    using ::frostbyte::DriveBrake;
    if (mode == DriveBrake::brake) {
        step_side(s, scrubbed(s.v_in_s, 0.0, scrub_V), dt_s);  // Wicklung kurzgeschlossen: wie 0 V an der Kennlinie
        return;
    }
    if (s.v_in_s == 0.0)
        return;
    const double dir = sign(s.v_in_s);
    const double a_max_in_s2 = p_.mu * p_.g_in_s2;
    double a_in_s2 = 0.0;
    if (mode == DriveBrake::coast) {
        if (std::isnan(p_.coast_kv_anteil))
            throw std::runtime_error("sim_params bremse.coast_kv_anteil fehlt (Bremsmodus coast, D-16)");
        a_in_s2 = std::clamp(
            (-p_.kS_V * dir - p_.coast_kv_anteil * p_.kV_V_per_in_s * s.v_in_s + scrub_V) / p_.kA_V_per_in_s2,
            -a_max_in_s2, a_max_in_s2);
    } else {  // hold
        if (std::isnan(p_.hold_a_in_s2))
            throw std::runtime_error("sim_params bremse.hold_a_in_s2 fehlt (Bremsmodus hold, D-16)");
        a_in_s2 = -dir * std::min(p_.hold_a_in_s2, a_max_in_s2);
    }
    double v_next = s.v_in_s + a_in_s2 * dt_s;
    if (v_next * s.v_in_s <= 0.0)
        v_next = 0.0;  // Stillstand, kein Zurückrollen
    s.v_in_s = v_next;
    s.dist_in += v_next * dt_s;
}

// Drehanteil d in [−1, 1] aus den Tempi, im Stand aus den Spannungen; 0/0 = 0 (kein NaN).
double DriveModel::turn_share(double links_V, double rechts_V) const {
    double l = links_.v_in_s, r = rechts_.v_in_s;
    if (l == 0.0 && r == 0.0) {
        l = links_V;
        r = rechts_V;
    }
    const double sum = std::abs(l) + std::abs(r);
    return sum > 0.0 ? std::clamp((r - l) / sum, -1.0, 1.0) : 0.0;
}

void DriveModel::step(double dt_s, double links_V, double rechts_V, ::frostbyte::DriveBrake brake) {
    if (sag_v_pro_v_ <= 0.0 && turn_friction_V_ <= 0.0) {  // ohne SIM-53-Effekte: Rechnung wie vorher
        if (brake == ::frostbyte::DriveBrake::off) {
            const double u_max_V = std::min(p_.motor_max_V, p_.akku_V);
            step_side(links_, std::clamp(links_V, -u_max_V, u_max_V) * gain_links_, dt_s);
            step_side(rechts_, std::clamp(rechts_V, -u_max_V, u_max_V) * gain_rechts_, dt_s);
        } else {
            brake_side(links_, brake, dt_s);
            brake_side(rechts_, brake, dt_s);
        }
    } else if (brake == ::frostbyte::DriveBrake::off) {
        // SIM-53: beides einmal je Schritt vor beiden Seiten berechnen (Reihenfolge links/rechts egal).
        double akku_V = p_.akku_V;
        if (sag_v_pro_v_ > 0.0) {
            const double ml = std::clamp(links_V, -p_.motor_max_V, p_.motor_max_V);
            const double mr = std::clamp(rechts_V, -p_.motor_max_V, p_.motor_max_V);
            const double moment_V =
                std::abs(ml - p_.kV_V_per_in_s * links_.v_in_s) + std::abs(mr - p_.kV_V_per_in_s * rechts_.v_in_s);
            akku_V = std::max(0.0, p_.akku_V - sag_v_pro_v_ * moment_V);
        }
        // Schrubben: Gegenspannung auf den Drehanteil, nach Begrenzung und Asymmetrie (wirkt am Boden, nicht im Motor).
        const double scrub_V = turn_friction_V_ > 0.0 ? turn_friction_V_ * turn_share(links_V, rechts_V) : 0.0;
        const double u_max_V = std::min(p_.motor_max_V, akku_V);
        step_side(links_, scrubbed(links_.v_in_s, std::clamp(links_V, -u_max_V, u_max_V) * gain_links_, scrub_V), dt_s);
        step_side(rechts_, scrubbed(rechts_.v_in_s, std::clamp(rechts_V, -u_max_V, u_max_V) * gain_rechts_, -scrub_V),
                  dt_s);
    } else {
        // Bremsmodi (D-16) mit Schrubben: brake wie 0 V, coast mit Gegenspannung, hold unverändert (der Motor hält
        // ohnehin bis zum Stillstand). Spannungen zählen hier nicht, also Drehanteil nur aus den Tempi.
        const double scrub_V = turn_friction_V_ > 0.0 ? turn_friction_V_ * turn_share(0.0, 0.0) : 0.0;
        brake_side(links_, brake, dt_s, scrub_V);
        brake_side(rechts_, brake, dt_s, -scrub_V);
    }

    // Halbimplizit wie die Seiten: neue Tempi, Heading in der Mitte des Schritts (keine Drift auf Kreisboegen).
    // Bogenmass nur hier fuer cos/sin; der Zustand bleibt in Grad.
    const double v_in_s = (links_.v_in_s + rechts_.v_in_s) / 2.0;
    const double dh_deg = heading_rate_deg_s() * dt_s;
    const double h_mid_rad = (h_deg_ + dh_deg / 2.0) * pi / 180.0;
    x_in_ += v_in_s * std::cos(h_mid_rad) * dt_s;
    y_in_ += v_in_s * std::sin(h_mid_rad) * dt_s;
    h_deg_ = wrap_deg(h_deg_ + dh_deg);
}

void DriveModel::set_position(double x_in, double y_in) {
    const double h_rad = h_deg_ * pi / 180.0;
    const double along_in = (x_in - x_in_) * std::cos(h_rad) + (y_in - y_in_) * std::sin(h_rad);
    for (Side* s : {&links_, &rechts_}) {
        s->dist_in += along_in;
        if (s->v_in_s * along_in < 0.0)
            s->v_in_s = 0.0;
    }
    x_in_ = x_in;
    y_in_ = y_in;
}

void DriveModel::displace(double dx_in, double dy_in) {
    const double h_rad = h_deg_ * pi / 180.0;
    const double along_in = dx_in * std::cos(h_rad) + dy_in * std::sin(h_rad);
    for (Side* s : {&links_, &rechts_})
        s->dist_in += along_in;
    x_in_ += dx_in;
    y_in_ += dy_in;
}

Pose DriveModel::pose() const { return Pose{x_in_, y_in_, h_deg_}; }

double DriveModel::heading_rate_deg_s() const {
    return (rechts_.v_in_s - links_.v_in_s) / p_.spurbreite_in * 180.0 / pi;
}

}  // namespace frostbyte::sim
