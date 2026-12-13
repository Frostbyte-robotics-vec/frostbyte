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
void apply_fields(const Json& j, const std::string& path, const Field (&fields)[N], std::string_view text_key = {}) {
    require_object(j, path);
    for (std::size_t i = 0; i < j.size(); ++i) {
        const std::string& key = j.key(i);
        if (comment(key) || (!text_key.empty() && key == text_key))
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
                            {"blocked_min_motion_deg", &m.blocked_min_motion_deg},
                            {"ff_ks_v", &m.ff_ks_v},
                            {"ff_kv_v_per_in_s", &m.ff_kv_v_per_in_s},
                            {"ff_ka_v_per_in_s2", &m.ff_ka_v_per_in_s2},
                            {"profile_v_max_in_s", &m.profile_v_max_in_s},
                            {"profile_a_max_in_s2", &m.profile_a_max_in_s2},
                            {"profile_turn_v_max_deg_s", &m.profile_turn_v_max_deg_s},
                            {"profile_turn_a_max_deg_s2", &m.profile_turn_a_max_deg_s2}};
    // D-15: mode ist Text (pid, profile), alle anderen Felder sind Zahlen.
    require_object(j, path);
    for (std::size_t i = 0; i < j.size(); ++i) {
        if (j.key(i) != "mode")
            continue;
        const std::string where = path + ".mode";
        if (j[i].type() != Json::Type::String)
            throw std::runtime_error("--gains: " + where + " muss Text sein (pid, profile)");
        const std::string& v = j[i].as_string();
        if (v == "pid")
            m.mode = MotionMode::pid;
        else if (v == "profile")
            m.mode = MotionMode::profile;
        else
            throw std::runtime_error("--gains: " + where + " = " + v + " ist unbekannt (pid, profile)");
    }
    apply_fields(j, path, fields, "mode");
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

void apply_gains(const Json& gains, RouteControl& robot_a, RouteControl& robot_b) {
    require_object(gains, "");
    // Auf Kopien arbeiten: ein Fehler lässt beide Roboter unverändert.
    RouteControl s = robot_a, r = robot_b;
    for (std::size_t i = 0; i < gains.size(); ++i) {
        const std::string& key = gains.key(i);
        if (comment(key))
            continue;
        if (key == "robot_a")
            apply_robot(gains[i], key, s);
        else if (key == "robot_b")
            apply_robot(gains[i], key, r);
        else
            throw std::runtime_error("--gains: unbekannter Roboter " + key + " (erlaubt: robot_a, robot_b)");
    }
    robot_a = s;
    robot_b = r;
}

void apply_gains_file(const std::string& path, RouteControl& robot_a, RouteControl& robot_b) {
    apply_gains(load_json_file(path), robot_a, robot_b);
}

}  // namespace frostbyte::sim
