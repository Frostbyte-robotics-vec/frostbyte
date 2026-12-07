#include <cmath>
#include <limits>

#include "core/units.hpp"
#include "doctest/doctest.h"
#include "estimation/localization.hpp"
#include "estimation/mcl_localizer.hpp"

// D-22: MclLocalizer hängt den Partikelfilter an Localization (Korrektur von x/y, Heading bleibt bei der IMU). Alle Zahlen sind
// Testwerte (Feld 50 in halb), nicht aus config/ oder sim_params.json.
using namespace frostbyte;

namespace {

constexpr double half_in = 50.0;
constexpr int N = 150;

LocalizationConfig loc_config() {
    LocalizationConfig c;
    c.scale = SensorScale{.tracking_wheel_diameter_in = 2.0,
                          .drive_wheel_diameter_in = 3.0,
                          .drive_wheel_per_motor_rev = 0.5,
                          .parallel_sign = 1,
                          .perpendicular_sign = 1,
                          .imu_sign = 1};
    c.odometry.geometry = TrackingGeometry{2.5, -3.0};
    c.odometry.drive = DriveOdometryParams{12.0, 3.0, 0.05, 0.2, 20};
    c.odometry.jump_in = 1.0;
    c.odometry.still_wheel_in = 0.01;
    c.odometry.still_drive_in = 0.1;
    c.odometry.still_cycles = 100000;
    c.reset_wait_cycles = 50;
    c.cycle_s = 0.01;
    return c;
}

MclConfig mcl_config() {
    MclConfig c;
    c.enabled = true;
    c.filter.sigma_range_in = 1.5;
    c.filter.outlier_fraction = 0.05;
    c.filter.min_range_in = 1.0;
    c.filter.max_range_in = 120.0;  // alle vier Wände messbar (sonst bleiben mehrdeutige Treffer, z. B. zwei Sensoren)
    c.filter.min_confidence = 20;
    c.filter.occlusion_margin_in = 4.0;
    c.filter.motion_xy_per_in = 0.03;
    c.filter.motion_xy_floor_in = 0.15;
    c.filter.motion_heading_deg = 0.05;
    c.filter.resample_n_eff = 0.5;
    c.every_n_cycles = 1;
    c.init_sigma_xy_in = 10.0;
    c.init_sigma_heading_deg = 1.0;
    c.gain = 1.0;
    c.max_correction_in = 2.0;
    return c;
}

MclMounts mounts() {
    MclMounts m;
    m[0] = {6.0, 0.0, 0.0};
    m[1] = {-6.0, 0.0, 180.0};
    m[2] = {0.0, 5.0, 90.0};
    m[3] = {0.0, -5.0, -90.0};
    return m;
}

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

MclReadings readings_at(const Pose& truth) {
    const MclMounts m = mounts();
    MclReadings r;
    for (int i = 0; i < 4; ++i) {
        r[i].valid = true;
        r[i].distance_in = ideal(truth, m[i]);
        r[i].confidence = 60;
    }
    return r;
}

LocalizationInputs inputs(double drive_in, double heading_deg) {
    LocalizationInputs in;
    in.left_in = in.right_in = in.parallel_in = drive_in;
    in.imu_heading_deg = heading_deg;
    return in;
}

double dist(const Pose& a, const Pose& b) { return std::hypot(a.x_in - b.x_in, a.y_in - b.y_in); }

}  // namespace

TEST_CASE("Localization::shift_pose: verschiebt x und y, Bezugswerte bleiben") {
    Localization loc(loc_config());
    REQUIRE(loc.ready());
    REQUIRE(loc.reset(Pose{1.0, 2.0, 0.0}, inputs(0.0, 0.0)));
    CHECK(loc.shift_pose(3.0, -1.0));
    CHECK(loc.pose().x_in == doctest::Approx(4.0));
    CHECK(loc.pose().y_in == doctest::Approx(1.0));
    loc.update(inputs(1.0, 0.0));  // kein Sprung, kein Rückfall
    CHECK_FALSE(loc.degraded());
    CHECK(loc.pose().x_in == doctest::Approx(5.0).epsilon(0.01));
}

TEST_CASE("Localization::shift_pose: ohne Start oder mit NaN ändert sich nichts") {
    Localization loc(loc_config());
    CHECK_FALSE(loc.shift_pose(1.0, 1.0));
    REQUIRE(loc.reset(Pose{}, inputs(0.0, 0.0)));
    CHECK_FALSE(loc.shift_pose(std::numeric_limits<double>::quiet_NaN(), 0.0));
    CHECK(loc.pose().x_in == 0.0);
}

TEST_CASE("MclConfig: Prüfung") {
    CHECK(mcl_config_valid(mcl_config()));
    MclConfig c = mcl_config();
    c.every_n_cycles = 0;
    CHECK_FALSE(mcl_config_valid(c));
    c = mcl_config();
    c.gain = 1.5;
    CHECK_FALSE(mcl_config_valid(c));
    c = mcl_config();
    c.max_correction_in = 0.0;
    CHECK_FALSE(mcl_config_valid(c));
    c = mcl_config();
    c.filter.sigma_range_in = std::numeric_limits<double>::quiet_NaN();
    CHECK_FALSE(mcl_config_valid(c));
}

TEST_CASE("MclLocalizer: korrigiert eine falsche Startpose der Lokalisierung (Rampe begrenzt je Takt)") {
    Localization loc(loc_config());
    const Pose truth{12.0, -6.0, 40.0};
    // Die Lokalisierung startet 7/6 in daneben (z. B. falsch aufgestellt).
    REQUIRE(loc.reset(Pose{truth.x_in + 7.0, truth.y_in + 6.0, truth.heading_deg}, inputs(0.0, truth.heading_deg)));
    MclLocalizer<N> mcl(mcl_config(), 17);
    int reads = 0;
    double max_step = 0.0;
    for (int i = 0; i < 150; ++i) {
        loc.update(inputs(0.0, truth.heading_deg));
        const Pose before = loc.pose();
        mcl.step(loc, mounts(), half_in, [&] {
            ++reads;
            return readings_at(truth);
        });
        max_step = std::fmax(max_step, dist(before, loc.pose()));
    }
    CHECK(reads == 149);  // der erste Takt setzt nur die Wolke
    CHECK(dist(loc.pose(), truth) < 1.5);
    CHECK(max_step <= 2.0 + 1e-9);                                        // max_correction_in
    CHECK(loc.pose().heading_deg == doctest::Approx(truth.heading_deg));  // Heading bleibt bei der IMU
}

TEST_CASE("MclLocalizer: every_n_cycles liest die Sensoren nur im n-ten Takt") {
    Localization loc(loc_config());
    REQUIRE(loc.reset(Pose{}, inputs(0.0, 0.0)));
    MclConfig c = mcl_config();
    c.every_n_cycles = 4;
    MclLocalizer<N> mcl(c, 1);
    int reads = 0;
    for (int i = 0; i < 40; ++i) {
        loc.update(inputs(0.0, 0.0));
        mcl.step(loc, mounts(), half_in, [&] {
            ++reads;
            return readings_at(Pose{});
        });
    }
    CHECK(reads == 9);  // 40 Takte: der erste setzt nur die Wolke, danach jeder vierte (39 / 4)
}

TEST_CASE("MclLocalizer: aus (enabled = false) oder Lokalisierung nicht gestartet: nichts gelesen, Pose unverändert") {
    Localization loc(loc_config());
    int reads = 0;
    auto reader = [&] {
        ++reads;
        return readings_at(Pose{});
    };
    MclLocalizer<N> on(mcl_config(), 1);
    on.step(loc, mounts(), half_in, reader);  // nicht gestartet
    CHECK(reads == 0);
    REQUIRE(loc.reset(Pose{3.0, 3.0, 0.0}, inputs(0.0, 0.0)));
    MclConfig off = mcl_config();
    off.enabled = false;
    MclLocalizer<N> mcl(off, 1);
    for (int i = 0; i < 10; ++i) {
        loc.update(inputs(0.0, 0.0));
        mcl.step(loc, mounts(), half_in, reader);
    }
    CHECK(reads == 0);
    CHECK(loc.pose().x_in == doctest::Approx(3.0));
}

TEST_CASE("MclLocalizer: neuer Lauf (Reset der Lokalisierung) startet die Wolke neu") {
    Localization loc(loc_config());
    const Pose truth{-10.0, 10.0, 0.0};
    REQUIRE(loc.reset(Pose{truth.x_in + 5.0, truth.y_in, 0.0}, inputs(0.0, 0.0)));
    MclLocalizer<N> mcl(mcl_config(), 5);
    for (int i = 0; i < 100; ++i) {
        loc.update(inputs(0.0, 0.0));
        mcl.step(loc, mounts(), half_in, [&] { return readings_at(truth); });
    }
    REQUIRE(dist(loc.pose(), truth) < 1.5);
    // Nächster Lauf: wieder 6 in daneben; die alte Wolke (bei truth) darf nicht weiterwirken, die neue muss wieder finden.
    loc.request_reset(Pose{truth.x_in, truth.y_in - 6.0, 0.0});
    loc.update(inputs(0.0, 0.0));
    REQUIRE(loc.started());
    for (int i = 0; i < 100; ++i) {
        loc.update(inputs(0.0, 0.0));
        mcl.step(loc, mounts(), half_in, [&] { return readings_at(truth); });
    }
    CHECK(dist(loc.pose(), truth) < 1.5);
}

TEST_CASE("MclLocalizer: ohne verwertbare Messung bleibt die Pose stehen") {
    Localization loc(loc_config());
    REQUIRE(loc.reset(Pose{3.0, 3.0, 0.0}, inputs(0.0, 0.0)));
    MclLocalizer<N> mcl(mcl_config(), 2);
    for (int i = 0; i < 50; ++i) {
        loc.update(inputs(0.0, 0.0));
        mcl.step(loc, mounts(), half_in, [&] { return MclReadings{}; });  // alles ungültig
    }
    CHECK(loc.pose().x_in == doctest::Approx(3.0));
    CHECK(loc.pose().y_in == doctest::Approx(3.0));
}
