#include "sim/route_runner.hpp"

#include <cmath>
#include <stdexcept>

namespace frostbyte::sim {

std::vector<FieldPoint> load_field_points(const Json& field) {
    std::vector<FieldPoint> out;
    for (const char* key : {"goals", "loader", "toggles", "posen"}) {
        const Json* list = field.find(key);
        if (list == nullptr)
            continue;
        for (std::size_t i = 0; i < list->size(); ++i) {
            const Json& p = (*list)[i];
            FieldPoint f;
            f.id = p.at("id").as_string();
            f.loader = std::string(key) == "loader";
            if (!p.at("x_in").is_null() && !p.at("y_in").is_null())
                f.xy_in = std::make_pair(p.at("x_in").as_number(), p.at("y_in").as_number());
            out.push_back(std::move(f));
        }
    }
    return out;
}

namespace {

const char* op_text(RouteOp op) {
    switch (op) {
        case RouteOp::target_p10: return "target_p10";
        case RouteOp::start: return "start";
        case RouteOp::goto_name: return "goto";
        case RouteOp::goto_pose: return "goto_pose";
        case RouteOp::turn: return "turn";
        case RouteOp::intake: return "intake";
        case RouteOp::cycle: return "cycle";
        case RouteOp::toggle: return "toggle";
        case RouteOp::signal: return "signal";
        case RouteOp::wait_for: return "wait_for";
        case RouteOp::wait: return "wait";
        case RouteOp::parallel: return "parallel";
        case RouteOp::repeat: return "repeat";
        case RouteOp::at: return "at";
        case RouteOp::end_hold: return "end_hold";
        case RouteOp::wall_reset: return "wall_reset";
    }
    return "?";
}

int now_ms(double now_s) { return static_cast<int>(std::llround(now_s * 1000.0)); }

const char* robot_text(RouteRobot r) { return r == RouteRobot::robot_a ? "robot_a" : "robot_b"; }

}  // namespace

void SimRouteExecutor::begin_motion(int lane, const MotionCommand& cmd, double now_s) {
    if (motion_lane_ >= 0 && motion_lane_ != lane)
        lanes_[motion_lane_].status = StepStatus::failed;  // eine Bewegung zur Zeit
    if (motion_.request(cmd, now_s)) {
        motion_lane_ = lane;
        lanes_[lane].status = StepStatus::running;
    } else {
        motion_lane_ = -1;
        lanes_[lane].status = StepStatus::failed;
    }
}

void SimRouteExecutor::begin_game_op(int lane, const CycleTicket& t) {
    LaneRec& l = lanes_[lane];
    if (!t.accepted) {
        l.status = StepStatus::failed;
        return;
    }
    l.game_op = true;
    l.game_ok = t.ok;
    l.done_ms = t.done_ms;
    l.status = StepStatus::running;
}

void SimRouteExecutor::start(int lane, const RouteCmd& cmd, double now_s) {
    LaneRec& l = lanes_[lane];
    l = LaneRec{};
    switch (cmd.op) {
        case RouteOp::goto_name: {
            const double to = cmd.timeout_s > 0.0 ? cmd.timeout_s : cfg_.goto_s;
            l.status = StepStatus::failed;
            for (const FieldPoint& p : points_)
                if (p.id == cmd.name) {
                    last_goto_loader_ = p.loader;
                    if (p.xy_in)  // null: nicht vermessen, kein Ziel erfinden
                        begin_motion(lane,
                                     MotionCommand::move_to(p.xy_in->first, p.xy_in->second, to, false, cmd.tol_in),
                                     now_s);
                    break;
                }
            break;
        }
        case RouteOp::goto_pose:
            last_goto_loader_ = false;
            begin_motion(lane,
                         MotionCommand::move_to(cmd.x_in, cmd.y_in, cmd.timeout_s > 0.0 ? cmd.timeout_s : cfg_.goto_s),
                         now_s);
            break;
        case RouteOp::turn:
            begin_motion(lane, MotionCommand::turn_to(cmd.h_deg, cmd.timeout_s > 0.0 ? cmd.timeout_s : cfg_.turn_s),
                         now_s);
            break;
        case RouteOp::signal:
            bus_.insert(std::string(robot_text(self_)) + "." + cmd.name);
            l.status = StepStatus::done;
            break;
        case RouteOp::wait_for:
            l.waiting = true;
            l.wait_robot = cmd.robot;
            l.wait_name = cmd.name;
            l.status = StepStatus::running;
            break;
        case RouteOp::intake:
            if (game_ == nullptr) {  // ohne Spielzustand Platzhalter (ADR-031)
                l.status = StepStatus::done;
                break;
            }
            {
                const bool loader = last_goto_loader_;
                // Vom Boden: das nächste Objekt in Reichweite (SIM-34). Umgestoßen heißt langsamer und unsicherer;
                // geglückt heißt weg aus dem Kollisionsfeld (entschieden beim Start, wie das Ergebnis der Aufnahme).
                const int obj = !loader && floor_.field
                                    ? floor_.field->nearest_pickup(
                                          Box{pose_.x_in, pose_.y_in, floor_.length_in, floor_.width_in, pose_.h_deg})
                                    : -1;
                const CycleTicket t =
                    game_->start_intake(now_ms(now_s), robot_index(), loader ? Source::loader : Source::floor,
                                        obj >= 0 ? floor_.field->pick_mod(obj) : PickMod{});
                if (t.accepted && t.ok && obj >= 0)
                    floor_.field->take(obj);
                begin_game_op(lane, t);
            }
            break;
        case RouteOp::cycle:
            if (game_ == nullptr) {
                l.status = StepStatus::done;
                break;
            }
            {
                const int goal = game_->goal_index(cmd.name);
                if (goal < 0) {
                    l.status = StepStatus::failed;
                    break;
                }
                begin_game_op(lane, game_->start_cycle(now_ms(now_s), robot_index(), goal,
                                                       cmd.level == kRouteLevelAuto ? game_level_auto : cmd.level,
                                                       cmd.source == RouteSource::preload));
            }
            break;
        case RouteOp::toggle:
            if (game_ == nullptr) {
                l.status = StepStatus::done;
                break;
            }
            begin_game_op(lane, game_->start_toggle(now_ms(now_s), robot_index(), game_->toggle_index(cmd.name),
                                                    pose_.x_in, pose_.y_in));
            break;
        case RouteOp::wall_reset: {
            l.status = StepStatus::failed;
            if (wall_ == nullptr || wall_lane_ >= 0)
                break;  // ohne Hook kein Wand-Reset; zwei gleichzeitig gibt es nicht
            const std::string side = cmd.name;
            wall_side_ = side == "back"    ? DistanceSide::back
                         : side == "left"  ? DistanceSide::left
                         : side == "right" ? DistanceSide::right
                                           : DistanceSide::front;
            if (wall_->loc == nullptr)
                wall_step_.reject(WallResult::no_localization);
            else
                wall_step_.begin(wall_->cfg, wall_->half_field_in, wall_side_,
                                 wall_->present && wall_->present(wall_side_), *wall_->loc);
            l.status = StepStatus::running;
            wall_lane_ = lane;
            wall_last_s_ = -1.0;
            if (wall_step_.state() != WallStepState::running)
                wall_decided(lane);
            break;
        }
        default:  // start: Platzhalter ohne Modell (ADR-031)
            l.status = StepStatus::done;
            break;
    }
}

void SimRouteExecutor::wall_decided(int lane) {
    wall_->tokens.emplace_back(wall_step_.token());
    lanes_[lane].status = wall_step_.state() == WallStepState::accepted ? StepStatus::done : StepStatus::failed;
    wall_lane_ = -1;
}

StepStatus SimRouteExecutor::poll(int lane, double now_s) {
    LaneRec& l = lanes_[lane];
    if (lane == wall_lane_ && l.status == StepStatus::running && now_s != wall_last_s_) {
        wall_last_s_ = now_s;  // ein Messwert je Takt, auch wenn poll mehrmals kommt
        const hal::DistanceReading r = wall_->read ? wall_->read(wall_side_) : hal::DistanceReading{};
        if (wall_step_.update(r, *wall_->loc) != WallStepState::running)
            wall_decided(lane);
    }
    if (l.game_op && l.status == StepStatus::running && now_ms(now_s) >= l.done_ms)
        l.status = l.game_ok ? StepStatus::done : StepStatus::failed;
    if (l.waiting && bus_.count(std::string(robot_text(l.wait_robot)) + "." + l.wait_name) > 0) {
        l.waiting = false;
        l.status = StepStatus::done;
    }
    if (lane == motion_lane_) {
        switch (motion_.state()) {
            case MotionState::done: l.status = StepStatus::done; break;
            case MotionState::timeout:
            case MotionState::blocked: l.status = StepStatus::failed; break;
            case MotionState::running:
            case MotionState::idle: break;
        }
        if (l.status != StepStatus::running)
            motion_lane_ = -1;
    }
    return l.status;
}

StepStatus SimRouteExecutor::cancel(int lane, double now_s) {
    const StepStatus s = poll(lane, now_s);
    LaneRec& l = lanes_[lane];
    l.waiting = false;
    if (l.game_op && s == StepStatus::running)
        game_->cancel(now_ms(now_s), robot_index());  // Zyklus oder Aufnahme verfällt, nichts landet im Stapel
    l.game_op = false;
    if (lane == wall_lane_ && s == StepStatus::running) {  // Timeout: mit den bisherigen Messwerten entscheiden
        wall_step_.finish(*wall_->loc);
        wall_decided(lane);
        l.status = lanes_[lane].status;
        return l.status;
    }
    if (lane == motion_lane_)
        motion_lane_ = -1;  // Antrieb steht: step() gibt ohne aktive Bewegung 0 V aus
    l.status = s == StepStatus::done ? StepStatus::done : StepStatus::failed;
    return l.status;
}

RouteRunner::RouteRunner(std::vector<RouteCmd> cmds, const std::vector<FieldPoint>& points, SignalBus& bus,
                         RouteRobot self, const RouteControl& ctl, Game* game, FloorObjects floor)
    : cmds_(std::move(cmds)),
      lat_(ctl.lateral),
      ang_(ctl.angular),
      motion_(ctl.motion, lat_, ang_),
      exec_(motion_, points, bus, self, ctl.player, game, floor),
      player_(cmds_.data(), static_cast<int>(cmds_.size()), exec_, ctl.player) {
    if (player_.status() == RouteStatus::invalid)
        throw std::runtime_error("Route für den RoutePlayer ungültig (Struktur, Lanes oder Tiefe)");
}

std::pair<double, double> RouteRunner::step(int t_ms, const Pose& est, const Pose& truth) {
    const double t_s = t_ms / 1000.0;
    exec_.set_pose(truth);  // vor begin(): auch ein erster Schritt toggle sieht die Pose
    if (!begun_) {
        player_.begin(t_s);
        begun_ = true;
    }
    player_.update(t_s, t_s);  // Matchzeit = Simulationszeit
    if (!exec_.motion_active()) {
        const MotionState m = motion_.state();
        brake_ = m == MotionState::done || m == MotionState::timeout || m == MotionState::blocked;
        return {0.0, 0.0};
    }
    const MotionOutput o = motion_.update(t_s, ::frostbyte::Pose{est.x_in, est.y_in, est.h_deg});
    brake_ = o.brake;
    return {o.left_v, o.right_v};
}

std::string RouteRunner::step_text() const {
    const RouteCmd* c = player_.current_cmd();
    if (c == nullptr)
        return {};
    std::string s = std::to_string(c->line) + ":" + op_text(c->op);
    if (c->name[0] != '\0')
        s += std::string(" ") + c->name;
    return s;
}

}  // namespace frostbyte::sim
