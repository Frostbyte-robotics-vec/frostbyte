#include <cmath>
#include <limits>
#include <string>

#include "core/units.hpp"
#include "doctest/doctest.h"
#include "estimation/wall_reset.hpp"

// D-21: Distanzsensor gegen die Feldwände -> Koordinate quer zur Wand. Synthetisches Feld (halbe Größe 50 in) und
// synthetische Einbaulagen, nicht field.json oder config/.
using namespace frostbyte;

namespace {

constexpr double half_in = 50.0;

double nan_d() { return std::numeric_limits<double>::quiet_NaN(); }

WallResetParams params() {
    WallResetParams p;
    p.min_range_in = 1.0;
    p.max_range_in = 60.0;
    p.max_angle_deg = 15.0;
    p.max_jump_in = 3.0;
    p.corner_margin_in = 4.0;
    p.min_confidence = 20;
    return p;
}

// Abstand, den ein idealer Sensor in dieser Lage misst (Strahl bis zur nächsten Wand), unabhängig vom Code unter Test.
double ideal(const Pose& pose, const DistanceMount& m) {
    const double h = deg_to_rad(pose.heading_deg);
    const double sx = pose.x_in + std::cos(h) * m.x_in - std::sin(h) * m.y_in;
    const double sy = pose.y_in + std::sin(h) * m.x_in + std::cos(h) * m.y_in;
    const double a = deg_to_rad(pose.heading_deg + m.heading_offset_deg);
    double best = std::numeric_limits<double>::infinity();
    const double c = std::cos(a), s = std::sin(a);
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

hal::DistanceReading reading(double d_in, int confidence = 63) { return hal::DistanceReading{true, d_in, confidence}; }

// Sensor rechts am Roboter (y = -6), 2 in vor der Mitte, blickt nach rechts (-90°).
constexpr DistanceMount right_sensor{.x_in = 2.0, .y_in = -6.0, .heading_offset_deg = -90.0};

}  // namespace

TEST_CASE("wall_fix: Reset an jeder der vier Wände, Koordinate quer zur Wand, Heading und andere Achse bleiben") {
    struct Case {
        double heading_deg;  // Roboter blickt so, dass der rechte Sensor auf die Wand zeigt
        WallSide wall;
        WallAxis axis;
    };
    const Case cases[] = {{0.0, WallSide::minus_y, WallAxis::y},
                          {90.0, WallSide::plus_x, WallAxis::x},
                          {180.0, WallSide::plus_y, WallAxis::y},
                          {-90.0, WallSide::minus_x, WallAxis::x}};
    for (const Case& c : cases) {
        CAPTURE(c.heading_deg);
        const Pose truth{12.0, -7.0, c.heading_deg};
        const double d = ideal(truth, right_sensor);
        Pose believed = truth;
        (c.axis == WallAxis::x ? believed.x_in : believed.y_in) += 2.0;  // Odometrie liegt 2 in daneben
        const WallFix f = wall_fix(believed, right_sensor, reading(d), half_in, params());
        CHECK(f.result == WallResult::accepted);
        CHECK(f.wall == c.wall);
        CHECK(f.axis == c.axis);
        CHECK(f.value_in == doctest::Approx(c.axis == WallAxis::x ? truth.x_in : truth.y_in));
        CHECK(f.jump_in == doctest::Approx(-2.0));
    }
}

TEST_CASE("wall_fix: schräger Stand innerhalb der Grenze -> richtig umgerechnet, darüber abgelehnt") {
    const Pose truth{-20.0, 10.0, 8.0};  // 8° schräg zur unteren Wand
    const double d = ideal(truth, right_sensor);
    WallFix f = wall_fix(Pose{-20.0, 11.0, 8.0}, right_sensor, reading(d), half_in, params());
    REQUIRE(f.result == WallResult::accepted);
    CHECK(f.wall == WallSide::minus_y);
    CHECK(f.value_in == doctest::Approx(10.0));
    CHECK(f.angle_deg == doctest::Approx(8.0));

    const Pose steep{-20.0, 10.0, 20.0};
    f = wall_fix(steep, right_sensor, reading(ideal(steep, right_sensor)), half_in, params());
    CHECK(f.result == WallResult::angle);
}

TEST_CASE("wall_fix: verdeckter Sensor (Objekt im Weg, Messung zu kurz) -> Sprung zu groß, abgelehnt") {
    const Pose truth{0.0, 0.0, 0.0};
    const double d = ideal(truth, right_sensor);  // 44 in bis zur Wand
    const WallFix f = wall_fix(truth, right_sensor, reading(d - 20.0), half_in, params());
    CHECK(f.result == WallResult::jump);
    CHECK(f.jump_in == doctest::Approx(-20.0));  // die Messung würde den Roboter 20 in zur Wand (-y) schieben
    CHECK(wall_fix(truth, right_sensor, reading(d - 2.5), half_in, params()).result == WallResult::accepted);
}

TEST_CASE("wall_fix: ungültig, geringe Konfidenz, außerhalb der Reichweite") {
    const Pose p{0.0, 0.0, 0.0};
    CHECK(wall_fix(p, right_sensor, hal::DistanceReading{}, half_in, params()).result == WallResult::invalid);
    CHECK(wall_fix(p, right_sensor, reading(nan_d()), half_in, params()).result == WallResult::invalid);
    CHECK(wall_fix(p, right_sensor, reading(44.0, 10), half_in, params()).result == WallResult::low_confidence);
    CHECK(wall_fix(p, right_sensor, reading(44.0, -1), half_in, params()).result == WallResult::accepted);  // ohne Wert
    const Pose far{0.0, 40.0, 0.0};  // 84 in bis zur unteren Wand, Reichweite 60
    CHECK(wall_fix(far, right_sensor, reading(84.0), half_in, params()).result == WallResult::out_of_range);
    const Pose near{0.0, -43.5, 0.0};  // Sensor 0,5 in vor der Wand
    CHECK(wall_fix(near, right_sensor, reading(0.5), half_in, params()).result == WallResult::out_of_range);
}

TEST_CASE("wall_fix: Strahl nahe einer Ecke (zwei Wände fast gleich weit) -> abgelehnt") {
    // Sensor blickt 45° in die Ecke unten rechts: beide Wände gleich weit, außerdem zu schräg. Mit großer Winkelgrenze bleibt
    // nur die Ecke als Grund.
    WallResetParams p = params();
    p.max_angle_deg = 60.0;
    const DistanceMount diag{.x_in = 0.0, .y_in = 0.0, .heading_offset_deg = -45.0};
    const Pose pose{30.0, -30.0, 0.0};
    const WallFix f = wall_fix(pose, diag, reading(ideal(pose, diag)), half_in, p);
    CHECK(f.result == WallResult::corner);
    // 30° schräg, eine Wand klar näher: angenommen
    const DistanceMount d30{.x_in = 0.0, .y_in = 0.0, .heading_offset_deg = -60.0};
    const Pose q{0.0, -30.0, 0.0};
    CHECK(wall_fix(q, d30, reading(ideal(q, d30)), half_in, p).result == WallResult::accepted);
}

TEST_CASE("wall_fix: Einbaulage mit Versatz längs der Blickrichtung und quer dazu") {
    // Sensor vorn (x = 7), blickt nach vorn; Roboter blickt zur rechten Wand (+x)
    const DistanceMount front{.x_in = 7.0, .y_in = 1.5, .heading_offset_deg = 0.0};
    const Pose truth{33.0, 4.0, 0.0};
    const WallFix f = wall_fix(Pose{31.0, 4.0, 0.0}, front, reading(ideal(truth, front)), half_in, params());
    REQUIRE(f.result == WallResult::accepted);
    CHECK(f.wall == WallSide::plus_x);
    CHECK(f.value_in == doctest::Approx(33.0));
    CHECK(f.distance_in == doctest::Approx(10.0));
}

TEST_CASE("wall_fix: unsinnige Eingaben (Feldgröße, Einbaulage, Pose nicht endlich) -> invalid statt NaN") {
    const Pose p{0.0, 0.0, 0.0};
    CHECK(wall_fix(p, right_sensor, reading(44.0), nan_d(), params()).result == WallResult::invalid);
    CHECK(wall_fix(p, right_sensor, reading(44.0), 0.0, params()).result == WallResult::invalid);
    CHECK(wall_fix(p, DistanceMount{nan_d(), 0.0, 0.0}, reading(44.0), half_in, params()).result ==
          WallResult::invalid);
    CHECK(wall_fix(Pose{nan_d(), 0.0, 0.0}, right_sensor, reading(44.0), half_in, params()).result ==
          WallResult::invalid);
    CHECK(wall_fix(Pose{0.0, 0.0, 0.0}, right_sensor, reading(44.0), half_in, params()).result == WallResult::accepted);
}

TEST_CASE("wall_result_token: Token je Ergebnis, mit Achse und Sprung bei angenommen") {
    WallFix f;
    f.result = WallResult::accepted;
    f.axis = WallAxis::y;
    f.jump_in = 1.234;
    char buf[48];
    wall_fix_token(f, buf);
    CHECK(std::string(buf) == "WALL:ACCEPTED:Y:+1.23");
    f.jump_in = -0.5;
    f.axis = WallAxis::x;
    wall_fix_token(f, buf);
    CHECK(std::string(buf) == "WALL:ACCEPTED:X:-0.50");
    const WallResult rejected[] = {WallResult::invalid, WallResult::low_confidence, WallResult::out_of_range,
                                   WallResult::angle,   WallResult::jump,           WallResult::corner};
    const char* names[] = {"INVALID", "LOW_CONFIDENCE", "OUT_OF_RANGE", "ANGLE", "JUMP", "CORNER"};
    for (int i = 0; i < 6; ++i) {
        f.result = rejected[i];
        wall_fix_token(f, buf);
        CHECK(std::string(buf) == std::string("WALL:REJECTED:") + names[i]);
    }
}
