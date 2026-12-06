#include <chrono>
#include <cmath>
#include <limits>

#include "core/rng.hpp"
#include "core/units.hpp"
#include "doctest/doctest.h"
#include "estimation/particle_filter.hpp"

// D-22: Partikelfilter aus Odometrie und Distanzsensoren. Synthetisches Feld (halbe Größe 50 in), synthetische Einbaulagen und
// Filterwerte, nicht field.json, config/ oder sim_params.json. Die "Messung" rechnet der Test selbst (unabhängig vom Code).
using namespace frostbyte;

namespace {

constexpr double half_in = 50.0;
constexpr int N = 200;

McclParams params() {
    McclParams p;
    p.sigma_range_in = 1.5;
    p.outlier_fraction = 0.05;
    p.min_range_in = 1.0;
    p.max_range_in = 60.0;
    p.min_confidence = 20;
    p.occlusion_margin_in = 4.0;
    p.motion_xy_per_in = 0.03;
    p.motion_xy_floor_in = 0.15;
    p.motion_heading_deg = 0.05;
    p.resample_n_eff = 0.5;
    return p;
}

MclMounts mounts() {
    MclMounts m;
    m[0] = {6.0, 0.0, 0.0};     // vorn
    m[1] = {-6.0, 0.0, 180.0};  // hinten
    m[2] = {0.0, 5.0, 90.0};    // links
    m[3] = {0.0, -5.0, -90.0};  // rechts
    return m;
}

// Ideale Messung: Strahl bis zur nächsten Wand, unabhängig vom Code unter Test.
double ideal(const Pose& pose, const DistanceMount& m) {
    const double h = deg_to_rad(pose.heading_deg);
    const double sx = pose.x_in + std::cos(h) * m.x_in - std::sin(h) * m.y_in;
    const double sy = pose.y_in + std::sin(h) * m.x_in + std::cos(h) * m.y_in;
    const double a = deg_to_rad(pose.heading_deg + m.heading_offset_deg);
    const double c = std::cos(a), s = std::sin(a);
    double best = std::numeric_limits<double>::infinity();
    if (c > 1e-12)
        best = std::fmin(best, (half_in - sx) / c);
    if (c < -1e-12)
        best = std::fmin(best, (-half_in - sx) / c);
    if (s > 1e-12)
        best = std::fmin(best, (half_in - sy) / s);
    if (s < -1e-12)
        best = std::fmin(best, (-half_in - sy) / s);
    return best;
}

MclReadings readings_at(const Pose& truth, const MclMounts& m, Rng* noise = nullptr, double sigma = 0.0) {
    MclReadings r;
    for (int i = 0; i < 4; ++i) {
        r[i].valid = true;
        r[i].distance_in = ideal(truth, m[i]) + (noise ? noise->gaussian() * sigma : 0.0);
        r[i].confidence = 60;
    }
    return r;
}

double dist(const Pose& a, const Pose& b) { return std::hypot(a.x_in - b.x_in, a.y_in - b.y_in); }

}  // namespace

TEST_CASE("ParticleFilter: erwartete Reichweite stimmt mit dem unabhängig gerechneten Strahl überein") {
    const auto m = mounts();
    for (double h : {0.0, 30.0, 95.0, -140.0, 179.0}) {
        const Pose p{7.0, -12.0, h};
        const double hr = deg_to_rad(h);
        for (int i = 0; i < 4; ++i) {
            const double r = expected_wall_range(p.x_in, p.y_in, std::cos(hr), std::sin(hr), m[i],
                                                 std::cos(deg_to_rad(m[i].heading_offset_deg)),
                                                 std::sin(deg_to_rad(m[i].heading_offset_deg)), half_in);
            CHECK(r == doctest::Approx(ideal(p, m[i])));
        }
    }
}

TEST_CASE("ParticleFilter: gleicher Seed gibt byte-gleiche Schätzung") {
    const auto m = mounts();
    const Pose truth{10.0, -5.0, 30.0};
    auto run = [&](std::uint64_t seed) {
        ParticleFilter<N> f(params(), seed);
        f.init({20.0, 5.0, 30.0}, 12.0, 2.0);
        for (int i = 0; i < 20; ++i)
            f.update(readings_at(truth, m), m, half_in);
        return f.estimate();
    };
    const Pose a = run(1), b = run(1), c = run(2);
    CHECK(a.x_in == b.x_in);
    CHECK(a.y_in == b.y_in);
    CHECK(a.heading_deg == b.heading_deg);
    CHECK((a.x_in != c.x_in || a.y_in != c.y_in));
}

TEST_CASE("ParticleFilter: Konvergenz aus falscher Startpose (10 in daneben)") {
    const auto m = mounts();
    const Pose truth{10.0, -5.0, 30.0};
    Rng noise(99);
    ParticleFilter<N> f(params(), 3);
    f.init({truth.x_in + 8.0, truth.y_in + 7.0, 30.0}, 12.0, 1.0);
    CHECK(dist(f.estimate(), truth) > 5.0);
    for (int i = 0; i < 80; ++i) {
        f.predict(truth, truth);  // Stand: nur das Grundrauschen hält die Wolke lebendig (wie im Steuertakt)
        f.update(readings_at(truth, m, &noise, 0.3), m, half_in);
    }
    CHECK(dist(f.estimate(), truth) < 1.5);
}

TEST_CASE("ParticleFilter: Bewegung wird aus der Odometrie mitgeführt, Messung hält die Schätzung") {
    const auto m = mounts();
    Pose truth{-20.0, 0.0, 0.0};
    Rng noise(5);
    ParticleFilter<N> f(params(), 4);
    f.init(truth, 2.0, 1.0);
    Pose odo = truth;
    for (int i = 0; i < 60; ++i) {
        // Der Roboter fährt 0,3 in/Takt vorwärts; die Odometrie liefert 3 % zu viel Weg (Schlupf).
        truth.x_in += 0.3;
        const Pose before = odo;
        odo.x_in += 0.3 * 1.03;
        f.predict(before, odo);
        f.update(readings_at(truth, m, &noise, 0.3), m, half_in);
    }
    CHECK(dist(f.estimate(), truth) < 1.0);
    // Ohne Messung wüchse der Fehler der Odometrie weiter: die Schätzung ist näher an der Wahrheit als die Odometrie.
    CHECK(dist(f.estimate(), truth) < dist(odo, truth));
}

TEST_CASE("ParticleFilter: verdeckter Sensor (zu kurzer Wert) und ungültige Werte zählen nicht") {
    const auto m = mounts();
    const Pose truth{10.0, -5.0, 30.0};
    Rng noise(8);
    ParticleFilter<N> f(params(), 6);
    f.init({truth.x_in + 3.0, truth.y_in - 3.0, 30.0}, 5.0, 1.0);
    for (int i = 0; i < 40; ++i) {
        MclReadings r = readings_at(truth, m, &noise, 0.3);
        r[0].distance_in = 6.0;  // Objekt direkt vor dem Sensor: viel kürzer als die Wand
        r[1].valid = false;      // hinten: kein Wert
        r[2].confidence = 3;     // links: unsicher
        f.update(r, m, half_in);
    }
    // Es bleibt nur "rechts": die y-Koordinate (Wand rechts bei 30°) wird getroffen; x darf nicht verzerrt werden.
    const MclStats s = f.stats();
    CHECK(s.used == 1);
    CHECK(s.rejected == 3);
    CHECK(std::isfinite(f.estimate().x_in));
    CHECK(dist(f.estimate(), truth) < 8.0);
}

TEST_CASE("ParticleFilter: ohne brauchbare Sensoren bleibt die Schätzung stehen (kein Resampling, keine NaN)") {
    const auto m = mounts();
    ParticleFilter<N> f(params(), 7);
    f.init({1.0, 2.0, 10.0}, 1.0, 1.0);
    const Pose before = f.estimate();
    MclReadings none{};
    f.update(none, m, half_in);
    CHECK(f.stats().used == 0);
    CHECK(f.estimate().x_in == before.x_in);
    CHECK(f.estimate().y_in == before.y_in);
}

TEST_CASE("ParticleFilter: Heading-Mittel ist zirkulär (+179° und -179° ergeben ±180°, nicht 0°)") {
    ParticleFilter<N> f(params(), 9);
    f.init({0.0, 0.0, 180.0}, 0.0, 1.0);
    const double h = f.estimate().heading_deg;
    CHECK(std::fabs(std::fabs(h) - 180.0) < 1.0);
    // Predict über die Naht: 179° -> -179° ist eine Drehung um +2°, nicht um -358°.
    f.init({0.0, 0.0, 179.0}, 0.0, 0.0);
    f.predict(Pose{0.0, 0.0, 179.0}, Pose{0.0, 0.0, -179.0});
    CHECK(std::fabs(wrap_deg(f.estimate().heading_deg - (-179.0))) < 0.5);
}

TEST_CASE("ParticleFilter: nicht endliche Eingaben verändern nichts") {
    const auto m = mounts();
    ParticleFilter<N> f(params(), 10);
    f.init({1.0, 2.0, 10.0}, 1.0, 1.0);
    const Pose before = f.estimate();
    const double nan = std::numeric_limits<double>::quiet_NaN();
    f.predict(Pose{nan, 0.0, 0.0}, Pose{0.0, 0.0, 0.0});
    MclReadings r = readings_at(Pose{1.0, 2.0, 10.0}, m);
    r[0].distance_in = nan;
    f.update(r, m, half_in);
    CHECK(std::isfinite(f.estimate().x_in));
    CHECK(std::isfinite(f.estimate().y_in));
    CHECK(dist(f.estimate(), before) < 3.0);
}

TEST_CASE("McclParams: Prüfung der Werte") {
    CHECK(mccl_params_valid(params()));
    McclParams p = params();
    p.sigma_range_in = 0.0;
    CHECK_FALSE(mccl_params_valid(p));
    p = params();
    p.outlier_fraction = 1.5;
    CHECK_FALSE(mccl_params_valid(p));
    p = params();
    p.max_range_in = std::numeric_limits<double>::quiet_NaN();
    CHECK_FALSE(mccl_params_valid(p));
}

TEST_CASE("ParticleFilter: Rechenzeit je Takt (predict + update, 4 Sensoren) bleibt weit unter dem Budget") {
    // Laptop-Grenze absichtlich großzügig (Test darf in der CI nicht flackern). Das Brain-Budget steht im ADR-058: das Brain
    // ist etwa 20-50x langsamer; Messung am Roboter unter "Hardware-Prüfung" des Tickets.
    const auto m = mounts();
    const Pose truth{10.0, -5.0, 30.0};
    ParticleFilter<N> f(params(), 12);
    f.init(truth, 5.0, 1.0);
    const MclReadings r = readings_at(truth, m);
    const int cycles = 2000;
    const auto t0 = std::chrono::steady_clock::now();
    for (int i = 0; i < cycles; ++i) {
        f.predict(truth, truth);
        f.update(r, m, half_in);
    }
    const auto t1 = std::chrono::steady_clock::now();
    const double us = std::chrono::duration<double, std::micro>(t1 - t0).count() / cycles;
    MESSAGE("Laptop: " << us << " us je Takt mit N=" << N);
    CHECK(us < 500.0);
}
