#pragma once

#include <cmath>
#include <cstdio>
#include <limits>

#include "core/units.hpp"
#include "estimation/pose.hpp"
#include "hal/interface/distance.hpp"

// Wand-Reset mit einem Distanzsensor (D-21, ADR-056). Steht der Roboter etwa parallel zu einer Feldwand, ergibt der Abstand
// zur Wand die Koordinate quer zur Wand neu (x vor der linken/rechten, y vor der unteren/oberen Wand). Das Heading kommt
// weiter von der IMU und bleibt; die Koordinate längs der Wand auch. Reine Rechnung, kein Zustand.
//
// Ablauf: Sensorlage aus der Pose, Strahl gegen alle vier Wandlinien, nächster Treffer = erwartete Wand. Abgelehnt wird, wenn
// der Messwert ungültig oder unsicher ist, außerhalb der Reichweite liegt, der Strahl zu schräg auf die Wand trifft (dann
// trifft er leicht etwas anderes und Fehler im Heading wirken stark), zwei Wände fast gleich weit sind (Ecke: welche hat er
// gesehen?) oder die neue Koordinate weiter als max_jump_in von der alten liegt (meist ein Objekt oder Roboter im Weg: die
// Messung ist dann zu kurz).
namespace frostbyte {

// Einbaulage im Roboter-System (x nach vorn, y nach links, Zoll) und Blickrichtung gegenüber der Roboter-Vorwärtsrichtung
// (gegen den Uhrzeigersinn positiv). Am Roboter messen: TODO(HW) in config/.
struct DistanceMount {
    double x_in = 0.0;
    double y_in = 0.0;
    double heading_offset_deg = 0.0;
};

constexpr bool distance_mount_valid(const DistanceMount& m) {
    auto finite = [](double v) { return v == v && v - v == 0.0; };  // std::isfinite ist erst ab C++23 constexpr
    return finite(m.x_in) && finite(m.y_in) && finite(m.heading_offset_deg);
}

struct WallResetParams {
    double min_range_in = 0.0;      // kürzere Messwerte sind unzuverlässig
    double max_range_in = 0.0;      // längere ebenso (Reichweite des Sensors)
    double max_angle_deg = 0.0;     // größter Winkel zwischen Strahl und Wandnormale
    double max_jump_in = 0.0;       // größte erlaubte Korrektur
    double corner_margin_in = 0.0;  // Abstand der zweitnächsten Wand muss mindestens so viel größer sein
    int min_confidence = 0;         // Konfidenz des Geräts darunter = unsicher (nur, wenn es eine liefert)
};

constexpr bool distance_params_valid(const WallResetParams& p) {
    auto finite = [](double v) { return v == v && v - v == 0.0; };
    return finite(p.min_range_in) && finite(p.max_range_in) && finite(p.max_angle_deg) && finite(p.max_jump_in) &&
           finite(p.corner_margin_in) && p.min_range_in >= 0.0 && p.max_range_in > p.min_range_in &&
           p.max_angle_deg > 0.0 && p.max_angle_deg < 90.0 && p.max_jump_in > 0.0 && p.corner_margin_in >= 0.0 &&
           p.min_confidence >= 0 && p.min_confidence <= 63;
}

// Die vier Einbauorte (Reihenfolge = Index in DistanceConfig::mount und Name im Routen-Befehl wall_reset).
enum class DistanceSide { front = 0, back = 1, left = 2, right = 3 };
constexpr int kDistanceSides = 4;

// Distanzsensoren je Roboter (config/). Ein Sensor mit nicht endlicher Einbaulage gilt als nicht verbaut bzw. nicht gemessen.
struct DistanceConfig {
    DistanceMount mount[kDistanceSides]{};
    WallResetParams wall{};
    int samples = 1;  // Messwerte je Wand-Reset (Median), Routen-Befehl wall_reset
};

enum class WallSide { none, plus_x, minus_x, plus_y, minus_y };
enum class WallAxis { none, x, y };
// no_sensor / no_localization: nur WallResetStep (Routen-Befehl ohne verbauten Sensor bzw. ohne laufende Lokalisierung).
enum class WallResult {
    accepted,
    invalid,
    low_confidence,
    out_of_range,
    angle,
    jump,
    corner,
    no_sensor,
    no_localization
};

struct WallFix {
    WallResult result = WallResult::invalid;
    WallSide wall = WallSide::none;
    WallAxis axis = WallAxis::none;
    double value_in = 0.0;     // neue Koordinate des Drehmittelpunkts auf axis (nur bei accepted übernehmen)
    double jump_in = 0.0;      // value_in minus alte Koordinate
    double angle_deg = 0.0;    // Winkel zwischen Strahl und Wandnormale
    double distance_in = 0.0;  // verwendeter Messwert
};

// half_field_in: halbe Innenweite des Felds (Wand bei ±half_field_in, Ursprung Feldmitte; field.json feld_in / 2).
inline WallFix wall_fix(const Pose& pose, const DistanceMount& m, const hal::DistanceReading& r, double half_field_in,
                        const WallResetParams& p) {
    WallFix f;
    f.distance_in = r.distance_in;
    if (!r.valid || !std::isfinite(r.distance_in) || !std::isfinite(half_field_in) || half_field_in <= 0.0 ||
        !distance_mount_valid(m) || !std::isfinite(pose.x_in) || !std::isfinite(pose.y_in) ||
        !std::isfinite(pose.heading_deg))
        return f;
    if (r.confidence >= 0 && r.confidence < p.min_confidence) {
        f.result = WallResult::low_confidence;
        return f;
    }
    if (r.distance_in < p.min_range_in || r.distance_in > p.max_range_in) {
        f.result = WallResult::out_of_range;
        return f;
    }

    // Sensorlage im Feld und Blickrichtung
    const double h = deg_to_rad(pose.heading_deg);
    const double off_x = std::cos(h) * m.x_in - std::sin(h) * m.y_in;
    const double off_y = std::sin(h) * m.x_in + std::cos(h) * m.y_in;
    const double sx = pose.x_in + off_x;
    const double sy = pose.y_in + off_y;
    const double a = deg_to_rad(pose.heading_deg + m.heading_offset_deg);
    const double c = std::cos(a);
    const double s = std::sin(a);

    // Strahl gegen die vier Wandlinien: nächster und zweitnächster Treffer
    constexpr double eps = 1e-9;
    const double inf = std::numeric_limits<double>::infinity();
    struct Hit {
        double t;
        WallSide wall;
    };
    const Hit hits[4] = {{c > eps ? (half_field_in - sx) / c : inf, WallSide::plus_x},
                         {c < -eps ? (-half_field_in - sx) / c : inf, WallSide::minus_x},
                         {s > eps ? (half_field_in - sy) / s : inf, WallSide::plus_y},
                         {s < -eps ? (-half_field_in - sy) / s : inf, WallSide::minus_y}};
    Hit best{inf, WallSide::none};
    double second = inf;
    for (const Hit& hit : hits) {
        if (!(hit.t >= 0.0))
            continue;  // Wand hinter dem Sensor (Sensor außerhalb des Felds) zählt nicht
        if (hit.t < best.t) {
            second = best.t;
            best = hit;
        } else if (hit.t < second) {
            second = hit.t;
        }
    }
    if (best.wall == WallSide::none)
        return f;  // invalid: Sensor liegt laut Pose außerhalb des Felds
    f.wall = best.wall;
    const bool on_x = best.wall == WallSide::plus_x || best.wall == WallSide::minus_x;
    f.axis = on_x ? WallAxis::x : WallAxis::y;
    const double dir = on_x ? c : s;  // Anteil der Blickrichtung auf die Wandnormale
    f.angle_deg = rad_to_deg(std::acos(std::fmin(1.0, std::fabs(dir))));
    if (f.angle_deg > p.max_angle_deg) {
        f.result = WallResult::angle;
        return f;
    }
    if (second - best.t < p.corner_margin_in) {
        f.result = WallResult::corner;
        return f;
    }

    // Wand liegt bei ±half: Sensor = Wand - Messung * Richtungsanteil; Mitte = Sensor - Einbauversatz
    const double wall_in =
        (best.wall == WallSide::plus_x || best.wall == WallSide::plus_y) ? half_field_in : -half_field_in;
    const double sensor_in = wall_in - r.distance_in * dir;
    f.value_in = sensor_in - (on_x ? off_x : off_y);
    f.jump_in = f.value_in - (on_x ? pose.x_in : pose.y_in);
    f.result = std::fabs(f.jump_in) > p.max_jump_in ? WallResult::jump : WallResult::accepted;
    return f;
}

// Token der Spalte `event` (docs/log_format.md): WALL:ACCEPTED:<X|Y>:<sprung, 2 Nachkommastellen, mit Vorzeichen> bzw.
// WALL:REJECTED:<grund>. Schreibt in buf (kein dynamischer Speicher).
template <int N>
void wall_fix_token(const WallFix& f, char (&buf)[N]) {
    static_assert(N >= 32, "Puffer für WALL-Token zu klein");
    const char* why = "INVALID";
    switch (f.result) {
        case WallResult::accepted: {
            // Ganzzahlig formatiert (kein Fließkomma-printf: läuft am Roboter im Steuer-Task, newlib-dtoa könnte Heap holen).
            const long c = std::isfinite(f.jump_in) ? std::lround(f.jump_in * 100.0) : 0;
            const long a = c < 0 ? -c : c;
            std::snprintf(buf, N, "WALL:ACCEPTED:%s:%c%ld.%02ld", f.axis == WallAxis::x ? "X" : "Y", c < 0 ? '-' : '+',
                          a / 100, a % 100);
            return;
        }
        case WallResult::invalid: why = "INVALID"; break;
        case WallResult::low_confidence: why = "LOW_CONFIDENCE"; break;
        case WallResult::out_of_range: why = "OUT_OF_RANGE"; break;
        case WallResult::angle: why = "ANGLE"; break;
        case WallResult::jump: why = "JUMP"; break;
        case WallResult::corner: why = "CORNER"; break;
        case WallResult::no_sensor: why = "NO_SENSOR"; break;
        case WallResult::no_localization: why = "NO_LOCALIZATION"; break;
    }
    std::snprintf(buf, N, "WALL:REJECTED:%s", why);
}

}  // namespace frostbyte
