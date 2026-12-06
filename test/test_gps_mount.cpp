#include <cmath>

#include "core/units.hpp"
#include "doctest/doctest.h"
#include "estimation/gps_mount.hpp"

using namespace frostbyte;

namespace {

// Testwerte, bewusst verschieden von config/: Sensor vorne rechts, um 90° gedreht eingebaut.
constexpr GpsMount mount{.x_in = 6.0, .y_in = -4.0, .heading_offset_deg = 90.0};

// Vorwärtsmodell für den Test: was der Sensor bei Roboterpose (cx, cy, h) misst.
hal::GpsReading sensor_at(double cx, double cy, double h_deg, const GpsMount& m, double err_in = 0.5) {
    const double h = deg_to_rad(h_deg);
    hal::GpsReading r;
    r.valid = true;
    r.x_in = cx + std::cos(h) * m.x_in - std::sin(h) * m.y_in;
    r.y_in = cy + std::sin(h) * m.x_in + std::cos(h) * m.y_in;
    r.heading_deg = wrap_deg(h_deg + m.heading_offset_deg);
    r.error_in = err_in;
    return r;
}

}  // namespace

TEST_CASE("gps_center_reading: Versatz in x und y und gedrehter Einbau werden herausgerechnet") {
    const GpsReading c = gps_center_reading(sensor_at(10.0, -20.0, 30.0, mount, 0.7), mount);
    REQUIRE(c.valid);
    CHECK(c.x_in == doctest::Approx(10.0));
    CHECK(c.y_in == doctest::Approx(-20.0));
    CHECK(c.heading_deg == doctest::Approx(30.0));
    CHECK(c.error_in == doctest::Approx(0.7));
}

TEST_CASE("gps_center_reading: Drehung auf der Stelle -> Mittelpunkt bleibt fest, Heading folgt") {
    for (int i = -180; i <= 180; i += 15) {
        const double h = static_cast<double>(i);
        const hal::GpsReading raw = sensor_at(-35.0, 48.0, h, mount);
        const GpsReading c = gps_center_reading(raw, mount);
        CAPTURE(i);
        CHECK(c.x_in == doctest::Approx(-35.0).epsilon(1e-9));
        CHECK(c.y_in == doctest::Approx(48.0).epsilon(1e-9));
        CHECK(std::fabs(wrap_deg(c.heading_deg - h)) < 1e-9);
    }
    // Gegenprobe: der Rohwert selbst wandert dabei auf einem Kreis (Radius = Versatz), sonst prüfte der Test nichts.
    const hal::GpsReading a = sensor_at(-35.0, 48.0, 0.0, mount);
    const hal::GpsReading b = sensor_at(-35.0, 48.0, 180.0, mount);
    CHECK(std::hypot(a.x_in - b.x_in, a.y_in - b.y_in) == doctest::Approx(2.0 * std::hypot(6.0, -4.0)));
}

TEST_CASE("gps_center_reading: ungültige oder nicht endliche Messung bleibt ungültig") {
    hal::GpsReading raw = sensor_at(0.0, 0.0, 0.0, mount);
    raw.valid = false;
    CHECK_FALSE(gps_center_reading(raw, mount).valid);
    raw = sensor_at(0.0, 0.0, 0.0, mount);
    raw.heading_deg = std::nan("");
    CHECK_FALSE(gps_center_reading(raw, mount).valid);
}

TEST_CASE("gps_mount_valid: nur endliche Werte") {
    CHECK(gps_mount_valid(mount));
    CHECK_FALSE(gps_mount_valid(GpsMount{.x_in = std::nan(""), .y_in = 0.0, .heading_offset_deg = 0.0}));
    CHECK_FALSE(gps_mount_valid(GpsMount{.x_in = 0.0, .y_in = 0.0, .heading_offset_deg = INFINITY}));
}
