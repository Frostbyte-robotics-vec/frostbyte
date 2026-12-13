#include <cmath>
#include <limits>
#include <string>
#include <vector>

#include "doctest/doctest.h"
#include "estimation/localization.hpp"
#include "match/route_player.hpp"
#include "sim/route_parser.hpp"
#include "sim/route_runner.hpp"

// D-21: Routen-Befehl wall_reset – Parser, Standard-Timeout im Player, Ablauf im Sim-Executor über den Hook.
// Synthetisches Feld (±50 in), synthetische Einbaulage und Messwerte.
using namespace frostbyte;
using namespace frostbyte::sim;

namespace {

RouteNames names() {
    RouteNames n;
    n.poses = {"P_START"};
    return n;
}

LocalizationConfig loc_config() {
    LocalizationConfig c;
    c.scale = SensorScale{.tracking_wheel_diameter_in = 2.0,
                          .drive_wheel_diameter_in = 3.0,
                          .drive_wheel_per_motor_rev = 0.5,
                          .parallel_sign = 1,
                          .perpendicular_sign = 1,
                          .imu_sign = 1};
    c.odometry.geometry = TrackingGeometry{0.0, 0.0};
    c.odometry.drive = DriveOdometryParams{12.0, 3.0, 0.05, 0.2, 20};
    c.odometry.jump_in = 1.0;
    c.odometry.still_wheel_in = 0.01;
    c.odometry.still_drive_in = 0.1;
    c.odometry.still_cycles = 1000;
    c.reset_wait_cycles = 50;
    c.cycle_s = 0.01;
    return c;
}

DistanceConfig distance_config() {
    const double nan_v = std::numeric_limits<double>::quiet_NaN();
    DistanceConfig d;
    d.mount[0] = DistanceMount{nan_v, nan_v, 0.0};
    d.mount[1] = DistanceMount{nan_v, nan_v, 180.0};
    d.mount[2] = DistanceMount{nan_v, nan_v, 90.0};
    d.mount[3] = DistanceMount{0.0, -6.0, -90.0};
    d.wall = WallResetParams{.min_range_in = 1.0,
                             .max_range_in = 60.0,
                             .max_angle_deg = 15.0,
                             .max_jump_in = 3.0,
                             .corner_margin_in = 4.0,
                             .min_confidence = 20};
    d.samples = 3;
    return d;
}

// Spielt die Route 1 s lang ab (Takt 10 ms) und liefert die Anzahl gescheiterter Schritte.
int play(const std::string& route, WallResetHook* hook) {
    const RouteResult parsed = parse_route(route, names());
    REQUIRE(parsed.ok());
    const std::vector<FieldPoint> points;
    SignalBus bus;
    RouteControl ctl;
    RouteRunner robot_b(parsed.cmds, points, bus, RouteRobot::robot_a, ctl);
    robot_b.set_wall_hook(hook);
    for (int t = 0; t <= 1000; t += 10)
        robot_b.step(t, sim::Pose{0.0, 0.0, 0.0}, sim::Pose{0.0, 0.0, 0.0});
    CHECK(robot_b.status() == RouteStatus::done);
    return robot_b.failed_steps();
}

const char* kRoute = "start pose x=0 y=0 h=0\nwall_reset right timeout=0.5\nend hold\n";

}  // namespace

TEST_CASE("route: wall_reset liest den Sensornamen und Timeouts, Unsinn wird abgelehnt") {
    const RouteResult r =
        parse_route("start P_START\nwall_reset left timeout=2 on_timeout=abort\nwall_reset front\nend hold\n", names());
    REQUIRE(r.ok());
    CHECK(r.cmds[1].op == RouteOp::wall_reset);
    CHECK(std::string(r.cmds[1].name) == "left");
    CHECK(r.cmds[1].timeout_s == 2.0);
    CHECK(r.cmds[1].on_timeout == RouteOnTimeout::abort);
    CHECK(std::string(r.cmds[2].name) == "front");
    CHECK(r.cmds[2].timeout_s < 0.0);
    const RouteResult bad = parse_route("start P_START\nwall_reset oben\nend hold\n", names());
    CHECK(bad.error_line == 2);
    CHECK(bad.error.find("Sensor 'oben'") != std::string::npos);
    CHECK_FALSE(parse_route("start P_START\nwall_reset\nend hold\n", names()).ok());
    CHECK_FALSE(parse_route("start P_START\nwall_reset left right\nend hold\n", names()).ok());
    CHECK(route_to_cpp(r.cmds, "kTest").find("RouteOp::wall_reset") != std::string::npos);
}

TEST_CASE("RoutePlayer: wall_reset ohne eigenes Timeout bekommt wall_reset_s") {
    // Executor, der nie fertig wird: der Player bricht nach dem Standard-Timeout ab.
    struct Never : RouteExecutor {
        double started = -1.0, cancelled = -1.0;
        bool wall = false;
        void start(int, const RouteCmd& c, double now) override {
            wall = c.op == RouteOp::wall_reset;
            if (wall)
                started = now;
        }
        StepStatus poll(int, double) override { return wall ? StepStatus::running : StepStatus::done; }
        StepStatus cancel(int, double now) override {
            cancelled = now;
            return StepStatus::failed;
        }
    } exec;
    const RouteResult r = parse_route("start P_START\nwall_reset right\nend hold\n", names());
    REQUIRE(r.ok());
    RoutePlayerConfig cfg;
    cfg.wall_reset_s = 0.3;
    RoutePlayer player(r.cmds.data(), static_cast<int>(r.cmds.size()), exec, cfg);
    player.begin(0.0);
    for (int t = 0; t <= 100; ++t)
        player.update(t * 0.01, t * 0.01);
    CHECK(exec.cancelled - exec.started == doctest::Approx(0.3).epsilon(0.05));
}

TEST_CASE("Sim-Executor: wall_reset sammelt Messwerte, setzt die Pose, Token im Hook") {
    Localization loc(loc_config());
    LocalizationInputs in;
    REQUIRE(loc.reset(frostbyte::Pose{}, in));
    int reads = 0;
    WallResetHook hook;
    hook.loc = &loc;
    hook.cfg = distance_config();
    hook.half_field_in = 50.0;
    hook.present = [](DistanceSide s) { return s == DistanceSide::right; };
    hook.read = [&](DistanceSide) {
        ++reads;
        return hal::DistanceReading{true, 45.0, 50};
    };
    CHECK(play(kRoute, &hook) == 0);
    CHECK(reads == 3);  // samples = 3, ein Messwert je Takt
    REQUIRE(hook.tokens.size() == 1);
    CHECK(hook.tokens[0] == "WALL:ACCEPTED:Y:+1.00");
    CHECK(loc.pose().y_in == doctest::Approx(1.0));
}

TEST_CASE("Sim-Executor: wall_reset abgelehnt -> Schritt gescheitert, Pose bleibt; Timeout entscheidet mit Teilmenge") {
    Localization loc(loc_config());
    LocalizationInputs in;
    REQUIRE(loc.reset(frostbyte::Pose{}, in));
    WallResetHook hook;
    hook.loc = &loc;
    hook.cfg = distance_config();
    hook.half_field_in = 50.0;
    hook.present = [](DistanceSide) { return true; };
    hook.read = [](DistanceSide) { return hal::DistanceReading{true, 20.0, 50}; };  // verdeckt
    CHECK(play(kRoute, &hook) == 1);
    REQUIRE(hook.tokens.size() == 1);
    CHECK(hook.tokens[0] == "WALL:REJECTED:JUMP");
    CHECK(loc.pose().y_in == 0.0);

    // Sensor liefert nur jeden 20. Takt: in 0,5 s nur 2 Messwerte -> das Timeout entscheidet mit diesen 2
    hook.tokens.clear();
    int k = 0;
    hook.read = [&](DistanceSide) {
        return ++k % 20 == 0 ? hal::DistanceReading{true, 44.5, 50} : hal::DistanceReading{};
    };
    CHECK(play(kRoute, &hook) == 0);
    REQUIRE(hook.tokens.size() == 1);
    CHECK(hook.tokens[0] == "WALL:ACCEPTED:Y:+0.50");
}

TEST_CASE("Sim-Executor: wall_reset ohne Sensor, ohne Lokalisierung, ohne Hook -> sofort gescheitert") {
    Localization loc(loc_config());
    LocalizationInputs in;
    REQUIRE(loc.reset(frostbyte::Pose{}, in));
    WallResetHook hook;
    hook.loc = &loc;
    hook.cfg = distance_config();
    hook.half_field_in = 50.0;
    CHECK(play(kRoute, &hook) == 1);  // present leer: kein Sensormodell
    REQUIRE(hook.tokens.size() == 1);
    CHECK(hook.tokens[0] == "WALL:REJECTED:NO_SENSOR");

    WallResetHook no_loc;
    no_loc.present = [](DistanceSide) { return true; };
    CHECK(play(kRoute, &no_loc) == 1);
    REQUIRE(no_loc.tokens.size() == 1);
    CHECK(no_loc.tokens[0] == "WALL:REJECTED:NO_LOCALIZATION");

    CHECK(play(kRoute, nullptr) == 1);
}
