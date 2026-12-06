#pragma once

#include <limits>
#include <string>

#include "control/drive_brake.hpp"
#include "sim/json.hpp"

// Fahrmodell der Simulation (SIM-02, ADR-008): Differentialantrieb, jede Seite mit der Kennlinie
// V = kS*sgn(v) + kV*v + kA*a am Rad (in/s), Schlupf als Beschleunigungsgrenze mu*g, Akku und Motor als
// Spannungsgrenze.
// Pose: Ursprung Feldmitte, 0 Grad = +x (rote -> blaue Station), Heading gegen den Uhrzeigersinn positiv.
namespace frostbyte::sim {

struct Pose {
    double x_in = 0.0;
    double y_in = 0.0;
    double h_deg = 0.0;
};

struct DriveParams {
    double kS_V = 0.0;
    double kV_V_per_in_s = 0.0;
    double kA_V_per_in_s2 = 0.0;
    double spurbreite_in = 0.0;
    double mu = 0.0;
    double motor_max_V = 0.0;  // hoechste Motorspannung, auch bei vollem Akku
    double akku_V = 0.0;
    double g_in_s2 = 0.0;
    // D-16, roboter.<name>.bremse (optional, schaetzung); NaN = fehlt (nur coast bzw. hold brauchen ihn).
    double coast_kv_anteil = std::numeric_limits<double>::quiet_NaN();  // Anteil von kV, der im Leerlauf bremst
    double hold_a_in_s2 = std::numeric_limits<double>::quiet_NaN();     // Verzögerung bis zum Stillstand (≤ mu·g)
};

// Liest roboter.<robot>.antrieb, roboter.<robot>.akku.spannung_V und welt.g_in_s2. Fehlt etwas oder ist es nicht positiv
// (kS darf 0 sein), gibt es std::runtime_error.
DriveParams load_drive_params(const Json& params, const std::string& robot);

class DriveModel {
public:
    DriveModel(const DriveParams& p, const Pose& start);

    // Zeit um dt_s weiterschalten. Die Spannungen werden auf +-min(motor_max_V, akku_V) begrenzt.
    // brake (D-16): off = Spannungen wie gegeben (0 V = Kennlinie mit Gegen-EMK, wie vor D-16); brake = wie 0 V;
    // coast = nur Haftreibung und coast_kv_anteil·kV; hold = Verzögerung hold_a_in_s2 (≤ mu·g) bis 0, dann Stillstand.
    // Mit Bremsmodus werden die Spannungen ignoriert. Fehlt der nötige Wert: std::runtime_error.
    void step(double dt_s, double links_V, double rechts_V,
              ::frostbyte::DriveBrake brake = ::frostbyte::DriveBrake::off);
    // Asymmetrie (SIM-50): Faktor auf die wirksame Spannung je Seite (nach der Begrenzung). Standard 1,0 / 1,0.
    void set_side_gain(double links, double rechts) {
        gain_links_ = links;
        gain_rechts_ = rechts;
    }
    // Akku-Einbruch (SIM-53): ein Akku für beide Seiten. Die Spannungsgrenze sinkt je Schritt um
    // v_pro_v · (|V_links − kV·v_links| + |V_rechts − kV·v_rechts|) (Momentanspannung als Maß für den Strom),
    // nie unter 0 und nie über akku_V. 0 = aus (Standard).
    void set_battery_sag(double v_pro_v) { sag_v_pro_v_ = v_pro_v; }
    // Drehreibung (SIM-53, Reifen schrubben): Gegenspannung auf den Drehanteil, rechts −f·d, links +f·d mit
    // d = (v_r − v_l) / (|v_l| + |v_r|) in [−1, 1] (±1 = Punktdrehung, 0 = geradeaus; im Stand aus den Spannungen).
    // Bremst nur die Drehung, nicht die Vorwärtsfahrt; stetig (kein sgn). 0 = aus (Standard).
    void set_turn_friction(double volts) { turn_friction_V_ = volts; }

    // Wahre Pose; h_deg in (-180, 180].
    Pose pose() const;
    // Nur für Kollisionen (SIM-09): setzt die Position, die Blickrichtung bleibt. Der Anteil der Verschiebung in
    // Fahrtrichtung geht vom Radweg ab (festgehaltene Räder stehen, der Encoder zählt ihn nicht); Tempo gegen
    // die Verschiebung wird null (SIM-26). Seitliches Verschieben ändert Radweg und Tempo nicht.
    void set_position(double x_in, double y_in);
    // Nur für Feldobjekte (SIM-30): verschiebt die Pose; der Anteil in Fahrtrichtung geht vom Radweg ab (der Roboter
    // schiebt das Objekt, kommt langsamer voran, die Odometrie zählt nur die echte Strecke). Das Tempo bleibt: anders als
    // set_position kein Anhalten, ein Cup ist keine Wand.
    void displace(double dx_in, double dy_in);
    double heading_rate_deg_s() const;

    // Weg und Tempo je Seite am Boden (was ein Encoder an dieser Seite ohne Fehler saehe).
    double links_in() const { return links_.dist_in; }
    double rechts_in() const { return rechts_.dist_in; }
    double links_in_s() const { return links_.v_in_s; }
    double rechts_in_s() const { return rechts_.v_in_s; }

private:
    struct Side {
        double v_in_s = 0.0;
        double dist_in = 0.0;
    };

    void step_side(Side& s, double volts, double dt_s) const;
    double turn_share(double links_V, double rechts_V) const;
    void brake_side(Side& s, ::frostbyte::DriveBrake mode, double dt_s, double scrub_V = 0.0) const;

    DriveParams p_;
    double x_in_;
    double y_in_;
    double h_deg_;  // immer in (-180, 180]
    double gain_links_ = 1.0;
    double gain_rechts_ = 1.0;
    double sag_v_pro_v_ = 0.0;
    double turn_friction_V_ = 0.0;
    Side links_;
    Side rechts_;
};

}  // namespace frostbyte::sim
