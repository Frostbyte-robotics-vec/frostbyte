#include "sim/distance_model.hpp"

#include <cmath>
#include <limits>
#include <stdexcept>
#include <string>

#include "core/units.hpp"
#include "sim/sensor_models.hpp"

namespace frostbyte::sim {

namespace {

// Eigener Zufallsstrom (Kennzahl 9; 1–3 sensor_models.cpp, 4–7 Lokalisierung, 8 zweite IMU in D-19).
constexpr std::uint64_t distance_id = 9;

double number(const Json& obj, const char* key) {
    const double v = obj.at(key).as_number();
    if (!std::isfinite(v))
        throw std::runtime_error(std::string("sim_params distanz: ") + key + " ist nicht endlich");
    return v;
}

double non_negative(const Json& obj, const char* key) {
    const double v = number(obj, key);
    if (v < 0.0)
        throw std::runtime_error(std::string("sim_params distanz: ") + key + " darf nicht negativ sein");
    return v;
}

constexpr const char* kSideNames[kDistanceSides] = {"vorn", "hinten", "links", "rechts"};

// Strahl gegen Kreis: kleinstes t >= 0; Punkt im Kreis -> unendlich (zählt nicht).
double hit_circle(double x, double y, double c, double s, const Circle& k) {
    const double dx = x - k.x_in, dy = y - k.y_in;
    const double cc = dx * dx + dy * dy - k.r_in * k.r_in;
    if (cc <= 0.0)
        return std::numeric_limits<double>::infinity();
    const double b = dx * c + dy * s;
    const double disc = b * b - cc;
    if (disc < 0.0)
        return std::numeric_limits<double>::infinity();
    const double t = -b - std::sqrt(disc);
    return t >= 0.0 ? t : std::numeric_limits<double>::infinity();
}

// Strahl gegen gedrehtes Rechteck (Slab-Verfahren im Rechtecksystem); Punkt im Rechteck -> unendlich.
double hit_box(double x, double y, double c, double s, const Box& b) {
    const double h = deg_to_rad(b.h_deg);
    const double ch = std::cos(h), sh = std::sin(h);
    const double px = ch * (x - b.x_in) + sh * (y - b.y_in);
    const double py = -sh * (x - b.x_in) + ch * (y - b.y_in);
    const double dx = ch * c + sh * s;
    const double dy = -sh * c + ch * s;
    const double hx = b.length_in / 2.0, hy = b.width_in / 2.0;
    if (std::fabs(px) <= hx && std::fabs(py) <= hy)
        return std::numeric_limits<double>::infinity();
    double t0 = 0.0, t1 = std::numeric_limits<double>::infinity();
    const double p[2] = {px, py}, d[2] = {dx, dy}, half[2] = {hx, hy};
    for (int i = 0; i < 2; ++i) {
        if (std::fabs(d[i]) < 1e-12) {
            if (std::fabs(p[i]) > half[i])
                return std::numeric_limits<double>::infinity();
            continue;
        }
        double a = (-half[i] - p[i]) / d[i], z = (half[i] - p[i]) / d[i];
        if (a > z)
            std::swap(a, z);
        t0 = std::fmax(t0, a);
        t1 = std::fmin(t1, z);
        if (t0 > t1)
            return std::numeric_limits<double>::infinity();
    }
    return t0;
}

}  // namespace

DistanceSimParams load_distance_params(const Json& sensoren) {
    DistanceSimParams p;
    const double nan_v = std::numeric_limits<double>::quiet_NaN();
    for (DistanceMount& m : p.mount)
        m = DistanceMount{nan_v, nan_v, nan_v};
    const Json* b = sensoren.find("distanz");
    if (!b)
        return p;
    p.enabled = b->at("aktiv").as_bool();
    p.max_range_in = non_negative(*b, "reichweite_in");
    p.sigma_in = non_negative(*b, "sigma_in");
    p.dropout_fraction = non_negative(*b, "aussetzer_anteil");
    if (p.dropout_fraction > 1.0)
        throw std::runtime_error("sim_params distanz: aussetzer_anteil liegt über 1");
    const Json& e = b->at("einbau");
    for (int i = 0; i < kDistanceSides; ++i)
        if (const Json* m = e.find(kSideNames[i]))
            p.mount[i] = DistanceMount{number(*m, "x_in"), number(*m, "y_in"), number(*m, "winkel_deg")};
    return p;
}

double ray_distance_in(double x_in, double y_in, double dir_deg, double half_field_in,
                       const std::vector<Circle>& circles, const std::vector<Box>& boxes) {
    const double a = deg_to_rad(dir_deg);
    const double c = std::cos(a), s = std::sin(a);
    double t = std::numeric_limits<double>::infinity();
    if (c > 1e-12)
        t = std::fmin(t, (half_field_in - x_in) / c);
    if (c < -1e-12)
        t = std::fmin(t, (-half_field_in - x_in) / c);
    if (s > 1e-12)
        t = std::fmin(t, (half_field_in - y_in) / s);
    if (s < -1e-12)
        t = std::fmin(t, (-half_field_in - y_in) / s);
    for (const Circle& k : circles)
        t = std::fmin(t, hit_circle(x_in, y_in, c, s, k));
    for (const Box& b : boxes)
        t = std::fmin(t, hit_box(x_in, y_in, c, s, b));
    return std::fmax(t, 0.0);
}

DistanceConfig sim_distance_config(const DistanceConfig& robot, const DistanceSimParams& p) {
    DistanceConfig c = robot;
    for (int i = 0; i < kDistanceSides; ++i)
        if (!distance_mount_valid(c.mount[i]))
            c.mount[i] = p.mount[i];
    return c;
}

DistanceModel::DistanceModel(const DistanceSimParams& p, double noise_scale, std::uint64_t seed)
    : p_(p), noise_scale_(noise_scale), rng_(Rng(seed ^ (distance_id * 0xD1B54A32D192ED03ull)).next()) {}

bool DistanceModel::present(DistanceSide side) const {
    return p_.enabled && distance_mount_valid(p_.mount[static_cast<int>(side)]);
}

hal::DistanceReading DistanceModel::measure(DistanceSide side, const Pose& truth, double half_field_in,
                                            const std::vector<Circle>& circles, const std::vector<Box>& boxes) {
    hal::DistanceReading r;
    if (!present(side))
        return r;
    const DistanceMount& m = p_.mount[static_cast<int>(side)];
    // Zufall immer in gleicher Menge ziehen (Aussetzer, Rauschen), damit der Strom nicht von der Geometrie abhängt.
    const bool dropout = rng_.uniform() < p_.dropout_fraction * noise_scale_;
    const double noise = gauss(rng_) * p_.sigma_in * noise_scale_;
    const double h = deg_to_rad(truth.h_deg);
    const double sx = truth.x_in + std::cos(h) * m.x_in - std::sin(h) * m.y_in;
    const double sy = truth.y_in + std::sin(h) * m.x_in + std::cos(h) * m.y_in;
    const double d = ray_distance_in(sx, sy, truth.h_deg + m.heading_offset_deg, half_field_in, circles, boxes) + noise;
    if (dropout || !(d >= 0.0) || d > p_.max_range_in)
        return r;
    r.valid = true;
    r.distance_in = d;
    r.confidence = 63;
    return r;
}

}  // namespace frostbyte::sim
