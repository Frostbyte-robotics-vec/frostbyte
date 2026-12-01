#include "sim/gains.hpp"

#include <cmath>
#include <stdexcept>
#include <string_view>

namespace frostbyte::sim {

namespace {

struct Field {
    std::string_view name;
    double* value;
};

bool comment(const std::string& key) { return !key.empty() && key[0] == '_'; }

void require_object(const Json& j, const std::string& path) {
    if (j.type() != Json::Type::Object)
        throw std::runtime_error("--gains: " + (path.empty() ? std::string("Datei") : path) + " muss ein Objekt sein");
}

template <std::size_t N>
void apply_fields(const Json& j, const std::string& path, const Field (&fields)[N]) {
    require_object(j, path);
    for (std::size_t i = 0; i < j.size(); ++i) {
        const std::string& key = j.key(i);
        if (comment(key))
            continue;
        const std::string where = path + "." + key;
        double* target = nullptr;
        for (const Field& f : fields)
            if (f.name == key)
                target = f.value;
        if (target == nullptr)
            throw std::runtime_error("--gains: unbekanntes Feld " + where);
        if (j[i].type() != Json::Type::Number)
            throw std::runtime_error("--gains: " + where + " muss eine Zahl sein");
        const double v = j[i].as_number();
        if (!std::isfinite(v) || v < 0.0)
            throw std::runtime_error("--gains: " + where + " muss endlich und >= 0 sein");
        *target = v;
    }
}

void apply_pid(const Json& j, const std::string& path, PidGains& g) {
    const Field fields[] = {{"kp", &g.kp},         {"ki", &g.ki},           {"kd", &g.kd},
                            {"i_zone", &g.i_zone}, {"i_max_v", &g.i_max_v}, {"out_max_v", &g.out_max_v}};
    apply_fields(j, path, fields);
}

void apply_motion(const Json& j, const std::string& path, MotionConfig& m) {
    const Field fields[] = {{"max_volts", &m.max_volts},
                            {"track_width_in", &m.track_width_in},
                            {"turn_tol_deg", &m.turn_tol_deg},
                            {"move_tol_in", &m.move_tol_in},
                            {"settle_s", &m.settle_s},
                            {"near_in", &m.near_in},
                            {"near_turn_deg", &m.near_turn_deg},
                            {"min_move_v", &m.min_move_v},
                            {"lookahead_in", &m.lookahead_in},
                            {"follow_max_volts", &m.follow_max_volts},
                            {"blocked_window_s", &m.blocked_window_s},
                            {"blocked_min_effort_v", &m.blocked_min_effort_v},
                            {"blocked_min_motion_in", &m.blocked_min_motion_in},
                            {"blocked_min_motion_deg", &m.blocked_min_motion_deg}};
    apply_fields(j, path, fields);
}

// D-16: einziges Textfeld, Bremsmodus des Antriebs.
void apply_drive(const Json& j, const std::string& path, RouteControl& c) {
    require_object(j, path);
    for (std::size_t i = 0; i < j.size(); ++i) {
        const std::string& key = j.key(i);
        if (comment(key))
            continue;
        const std::string where = path + "." + key;
        if (key != "brake_mode")
            throw std::runtime_error("--gains: unbekanntes Feld " + where + " (erlaubt: brake_mode)");
        if (j[i].type() != Json::Type::String)
            throw std::runtime_error("--gains: " + where + " muss Text sein (off, coast, brake, hold)");
        const std::string& v = j[i].as_string();
        if (v == "off")
            c.drive_brake = DriveBrake::off;
        else if (v == "coast")
            c.drive_brake = DriveBrake::coast;
        else if (v == "brake")
            c.drive_brake = DriveBrake::brake;
        else if (v == "hold")
            c.drive_brake = DriveBrake::hold;
        else
            throw std::runtime_error("--gains: " + where + " = " + v + " ist unbekannt (off, coast, brake, hold)");
    }
}

void apply_robot(const Json& j, const std::string& robot, RouteControl& c) {
    require_object(j, robot);
    for (std::size_t i = 0; i < j.size(); ++i) {
        const std::string& key = j.key(i);
        if (comment(key))
            continue;
        const std::string where = robot + "." + key;
        if (key == "lateral")
            apply_pid(j[i], where, c.lateral);
        else if (key == "angular")
            apply_pid(j[i], where, c.angular);
        else if (key == "motion")
            apply_motion(j[i], where, c.motion);
        else if (key == "drive")
            apply_drive(j[i], where, c);
        else
            throw std::runtime_error("--gains: unbekannter Block " + where +
                                     " (erlaubt: lateral, angular, motion, drive)");
    }
}

}  // namespace

void apply_gains(const Json& gains, RouteControl& stacker, RouteControl& runner) {
    require_object(gains, "");
    // Auf Kopien arbeiten: ein Fehler lässt beide Roboter unverändert.
    RouteControl s = stacker, r = runner;
    for (std::size_t i = 0; i < gains.size(); ++i) {
        const std::string& key = gains.key(i);
        if (comment(key))
            continue;
        if (key == "stacker")
            apply_robot(gains[i], key, s);
        else if (key == "runner")
            apply_robot(gains[i], key, r);
        else
            throw std::runtime_error("--gains: unbekannter Roboter " + key + " (erlaubt: stacker, runner)");
    }
    stacker = s;
    runner = r;
}

void apply_gains_file(const std::string& path, RouteControl& stacker, RouteControl& runner) {
    apply_gains(load_json_file(path), stacker, runner);
}

}  // namespace frostbyte::sim
