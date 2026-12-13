#pragma once

#include <functional>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "control/motion_controller.hpp"
#include "control/pid.hpp"
#include "estimation/wall_reset_step.hpp"
#include "match/route.hpp"
#include "match/route_player.hpp"
#include "sim/drive.hpp"
#include "sim/field_objects.hpp"
#include "sim/game.hpp"
#include "sim/json.hpp"

// Routen in der Simulation (A-04, ADR-031): der RoutePlayer (A-03) spielt eine geparste Route ab, ein Sim-Executor setzt goto
// und turn in MotionController-Befehle um. Das ist kein Vorgriff auf A-10 (Roboter-Adapter): intake, cycle und toggle sind
// hier Platzhalter ohne Modell und enden sofort mit done, solange kein Spielzustand läuft. Mit Spielzustand (SIM-22,
// ADR-032) lösen intake und cycle Aufnahme und Zyklus im Game aus. Zoll, Grad, Sekunden.
namespace frostbyte::sim {

// Koordinate eines Feldpunkts aus field.json; leer = null (noch nicht vermessen: nie nach (0, 0) fahren).
struct FieldPoint {
    std::string id;
    std::optional<std::pair<double, double>> xy_in;
    bool loader = false;  // steht in field.json unter loader (Quelle der Aufnahme: loader, sonst Boden)
};

// goals, loader, toggles und posen aus field.json mit ihren Koordinaten (fehlende Blöcke zählen als leer).
std::vector<FieldPoint> load_field_points(const Json& field);

// Reglerwerte und Standard-Timeouts je Roboter. Die Vorgaben sind neutral; frostbyte_sim setzt sie aus config/robot_a.hpp
// und config/robot_b.hpp, Tests setzen eigene (unabhängig von config/).
struct RouteControl {
    MotionConfig motion;
    PidGains lateral;
    PidGains angular;
    RoutePlayerConfig player;
    DriveBrake drive_brake =
        DriveBrake::off;  // D-16; frostbyte_sim setzt config::drive_brake, --gains drive.brake_mode
};

// Feldobjekte des Laufs für die Aufnahme vom Boden (SIM-34): field darf nullptr sein (dann wie SIM-22); Umrissmaße des
// Roboters, damit die Reichweite vom Umriss aus gilt.
struct FloorObjects {
    ObjectField* field = nullptr;
    double length_in = 0.0;
    double width_in = 0.0;
};

// Wand-Reset (D-21): was der Executor für `wall_reset` braucht. world.cpp füllt es je Roboter; ohne Hook scheitert der Befehl.
struct WallResetHook {
    frostbyte::Localization* loc = nullptr;                  // nullptr: Lokalisierung aus -> NO_LOCALIZATION
    std::function<bool(DistanceSide)> present;               // Sensor dieser Seite modelliert? leer: keiner
    std::function<hal::DistanceReading(DistanceSide)> read;  // Messwert dieses Takts
    DistanceConfig cfg{};                                    // config/<roboter>.hpp distance
    double half_field_in = 0.0;                              // field.json feld_in / 2
    std::vector<std::string> tokens;                         // neue WALL-Token; world.cpp hängt sie an die Logzeile
};

// Ereignisse, die ein Roboter sendet und der andere abwartet ("robot_a.<name>").
using SignalBus = std::set<std::string>;

// Routenbefehle für die Simulation. Eine Bewegung zur Zeit: startet eine zweite Lane goto/turn, scheitert die erste.
class SimRouteExecutor : public RouteExecutor {
public:
    // game: Spielzustand der Simulation oder nullptr (dann sind intake und cycle Platzhalter); self wählt den Roboter darin.
    SimRouteExecutor(MotionController& motion, const std::vector<FieldPoint>& points, SignalBus& bus, RouteRobot self,
                     const RoutePlayerConfig& cfg, Game* game = nullptr, FloorObjects floor = {})
        : motion_(motion), points_(points), bus_(bus), self_(self), cfg_(cfg), game_(game), floor_(floor) {}

    void start(int lane, const RouteCmd& cmd, double now_s) override;
    StepStatus poll(int lane, double now_s) override;
    StepStatus cancel(int lane, double now_s) override;

    // Wahre Pose des Roboters, vor jedem Routenschritt gesetzt: ob der Arm den Toggle erreicht, hängt von der wahren Lage ab,
    // nicht von der Schätzung (SIM-25).
    void set_pose(const Pose& p) { pose_ = p; }

    // true, solange eine Lane auf den Befehl des MotionController wartet.
    bool motion_active() const { return motion_lane_ >= 0; }

    void set_wall_hook(WallResetHook* h) { wall_ = h; }

private:
    struct LaneRec {
        StepStatus status = StepStatus::done;
        RouteRobot wait_robot = RouteRobot::none;
        std::string wait_name;
        bool waiting = false;
        bool game_op = false;  // intake/cycle im Game läuft bis done_ms
        bool game_ok = false;
        int done_ms = 0;
    };

    void begin_motion(int lane, const MotionCommand& cmd, double now_s);
    void begin_game_op(int lane, const CycleTicket& t);
    int robot_index() const { return self_ == RouteRobot::robot_b ? 1 : 0; }

    MotionController& motion_;
    const std::vector<FieldPoint>& points_;
    SignalBus& bus_;
    RouteRobot self_;
    RoutePlayerConfig cfg_;
    Game* game_;
    FloorObjects floor_;  // eine geglückte Aufnahme vom Boden nimmt das nächste Objekt weg (SIM-34)
    Pose pose_;
    bool last_goto_loader_ =
        false;  // letztes goto-Ziel war ein Ladepunkt: intake nimmt dann vom Loader, sonst vom Boden
    LaneRec lanes_[RoutePlayer::kMaxLanes];
    int motion_lane_ = -1;
    // Wand-Reset (D-21): höchstens einer zur Zeit
    void wall_decided(int lane);
    WallResetHook* wall_ = nullptr;
    WallResetStep wall_step_;
    DistanceSide wall_side_ = DistanceSide::front;
    int wall_lane_ = -1;
    double wall_last_s_ = -1.0;
};

// Alles, was ein Roboter für seine Route braucht, mit stabilen Adressen (Player und Executor halten Referenzen).
class RouteRunner {
public:
    RouteRunner(std::vector<RouteCmd> cmds, const std::vector<FieldPoint>& points, SignalBus& bus, RouteRobot self,
                const RouteControl& ctl, Game* game = nullptr, FloorObjects floor = {});
    RouteRunner(const RouteRunner&) = delete;
    RouteRunner& operator=(const RouteRunner&) = delete;

    // Einmal je Steuertakt: Player, dann Bewegung mit der geschätzten Pose (est); truth ist die wahre Pose (nur für die
    // Reichweite von toggle). Rückgabe: Spannung links/rechts.
    std::pair<double, double> step(int t_ms, const Pose& est, const Pose& truth);
    // D-16: Bremswunsch nach dem letzten step(): der MotionController steht in done/timeout/blocked (auch während
    // intake/cycle/wait danach). Abgebrochene Bewegungen (cancel) melden keinen.
    bool brake_requested() const { return brake_; }
    void set_wall_hook(WallResetHook* h) { exec_.set_wall_hook(h); }

    RouteStatus status() const { return player_.status(); }
    int failed_steps() const { return player_.failed_steps(); }
    // "Zeile:Befehl Name" für die Log-Spalte route_step; leer, wenn keine Route läuft.
    std::string step_text() const;

private:
    std::vector<RouteCmd> cmds_;
    Pid lat_;
    Pid ang_;
    bool brake_ = false;
    MotionController motion_;
    SimRouteExecutor exec_;
    RoutePlayer player_;
    bool begun_ = false;
};

}  // namespace frostbyte::sim
