#include "sim/world.hpp"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <memory>
#include <ostream>
#include <stdexcept>

#include "config/robot_a.hpp"
#include "config/robot_b.hpp"
#include "core/log_format.hpp"
#include "estimation/mcl_localizer.hpp"
#include "sim/json.hpp"
#include "sim/localization_sim.hpp"
#include "sim/route_parser.hpp"
#include "sim/rules.hpp"

namespace frostbyte::sim {

std::uint64_t Rng::next() {
    std::uint64_t z = (state_ += 0x9E3779B97F4A7C15ull);
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
    return z ^ (z >> 31);
}

double Rng::uniform() { return static_cast<double>(next() >> 11) * (1.0 / 9007199254740992.0); }

namespace {

constexpr double pi = 3.14159265358979323846;

// D-22: Partikelzahl des Filters in der Simulation = config/ (beide Roboter gleich, sonst müsste der Typ je Roboter wechseln).
constexpr int kSimParticles = config::robot_a::mcl_particles;
static_assert(config::robot_b::mcl_particles == kSimParticles, "mcl_particles muss in beiden Robotern gleich sein");

int positive_ms(const Json& welt, const char* key) {
    const double v = welt.at(key).as_number();
    const int ms = static_cast<int>(v);
    if (ms <= 0 || ms != v)
        throw std::runtime_error(std::string("sim_params welt.") + key + " muss eine positive ganze Zahl sein");
    return ms;
}

std::optional<Pose> start_pose(const Json& field, const std::string& id) {
    const Json& posen = field.at("posen");
    for (std::size_t i = 0; i < posen.size(); ++i) {
        const Json& p = posen[i];
        if (p.at("id").as_string() != id)
            continue;
        // null = noch nicht vermessen: keine Pose erfinden.
        if (p.at("x_in").is_null() || p.at("y_in").is_null() || p.at("h_deg").is_null())
            return std::nullopt;
        return Pose{p.at("x_in").as_number(), p.at("y_in").as_number(), p.at("h_deg").as_number()};
    }
    throw std::runtime_error("field.json: Pose " + id + " fehlt");
}

// Distanzmessungen eines Logtakts (D-27); NaN = leer (kein Sensor oder ungültig).
struct DistanceCols {
    double d_in[4] = {logfmt::none, logfmt::none, logfmt::none, logfmt::none};  // vorn, hinten, links, rechts
};

struct GameCols {
    int score;
    int has_cup;
    int has_pin;
    double lift_deg;
    double lift_set_deg;
};

class RobotLog {
public:
    RobotLog(const RobotSetup& robot, std::uint64_t seed, const std::string& build, std::ostream& out)
        : robot_(robot), out_(out) {
        char buf[256];
        if (logfmt::format_header(buf, sizeof buf, robot.name.c_str(), "sim", static_cast<std::int64_t>(seed),
                                  build.c_str()) >= static_cast<int>(sizeof buf))
            throw std::runtime_error("Log-Kopfzeile länger als " + std::to_string(sizeof buf) +
                                     " Byte (build zu lang?)");
        out_ << buf << '\n' << logfmt::columns << '\n';
    }

    // truth: wahre Pose aus dem Fahrmodell; leer, solange die Startpose null ist (keine Pose erfinden).
    // est: Pose aus Odometrie und IMU; gps: letzte GPS-Messung (nur wenn gültig); event: Ereignisse seit der letzten Zeile.
    // game: Punktestand des Teams aus dem Scorer und Besitz dieses Roboters; leer, solange die Simulation keinen
    // Spielzustand führt.
    void row(int t_ms, const std::optional<Pose>& truth, const std::optional<Pose>& est, const GpsSample* gps,
             const std::string& event, const std::string& route_step, const std::optional<GameCols>& game,
             const DistanceCols& dist) {
        logfmt::Row r;
        r.t_s = t_ms / 1000.0;
        r.robot = robot_.name.c_str();
        if (truth) {
            r.tx_in = truth->x_in;
            r.ty_in = truth->y_in;
            r.th_deg = truth->h_deg;
        }
        if (est) {
            r.x_in = est->x_in;
            r.y_in = est->y_in;
            r.h_deg = est->h_deg;
        }
        if (gps && gps->valid) {
            r.gx_in = gps->x_in;
            r.gy_in = gps->y_in;
            r.gh_deg = gps->heading_deg;
            r.g_err_in = gps->error_in;
        }
        if (game) {
            r.score = game->score;
            r.has_cup = game->has_cup;
            r.has_pin = game->has_pin;
            r.lift_deg = game->lift_deg;
            r.lift_set_deg = game->lift_set_deg;
        }
        r.d_front_in = dist.d_in[0];
        r.d_back_in = dist.d_in[1];
        r.d_left_in = dist.d_in[2];
        r.d_right_in = dist.d_in[3];
        if (!route_step.empty())
            r.route_step = route_step.c_str();
        if (!event.empty())
            r.event = event.c_str();
        char buf[512];
        if (logfmt::format_row(buf, sizeof buf, r) >= static_cast<int>(sizeof buf))
            throw std::runtime_error("Log-Zeile länger als " + std::to_string(sizeof buf) + " Byte (" + robot_.name +
                                     ", t = " + std::to_string(t_ms) + " ms)");
        out_ << buf << '\n';
    }

private:
    const RobotSetup& robot_;
    std::ostream& out_;
};

// Alles, was ein Roboter im Lauf braucht: Fahrmodell (wahre Größen), Sensormodelle, Schätzpose, Ereignisse.
struct RobotRun {
    RobotRun(const RobotSetup& s, std::uint64_t seed) : setup(s), sensor_seed(seed) {}

    const RobotSetup& setup;
    std::uint64_t sensor_seed;
    std::optional<DriveModel> drive;
    std::optional<OdometryModel> odo;
    std::optional<ImuModel> imu;
    std::optional<GpsModel> gps;
    std::optional<Pose> est;          // Pose, die Regler und Route sehen (mit Fusion: Odometrie plus GPS-Korrektur)
    Pose odo_pose;                    // reine Odometrie (Wegmesser + IMU), Eingang der Fusion
    std::optional<GpsFusion> fusion;  // SIM-44, nur wenn sensoren.fusion.aktiv
    GpsEventTracker gps_events;       // D-20: GPS-Token bei Wechsel des Ergebnisses, wie am Roboter
    // D-25: Pose mit Localization wie am Roboter (nur wenn sensoren.lokalisierung.aktiv); dann laufen odo/fusion nicht.
    std::optional<TrackingSensorModel> loc_sensors;
    std::optional<frostbyte::Localization> loc;
    Pose loc_truth;            // wahre Pose beim letzten Steuertakt (Weg der Tracking-Räder)
    double loc_left_in = 0.0;  // Weg der Antriebsseiten beim letzten Steuertakt
    double loc_right_in = 0.0;
    GpsSample gps_sample;
    double last_dist_in = 0.0;
    double last_measured_in = 0.0;
    std::pair<double, double> held_cmd{0.0, 0.0};  // letzte Ausgabe von closed_loop
    bool held_brake = false;  // D-16: Bremswunsch der Route beim letzten Steuertakt (closed_loop bremst nie)
    struct Delayed {
        double links_V = 0.0;
        double rechts_V = 0.0;
        bool brake = false;
    };
    std::vector<Delayed> delay;  // SIM-50: Befehle der letzten totzeit_ms (Ring), leer = keine
    std::size_t delay_pos = 0;
    std::string events;                  // seit dem letzten Log-Takt, mit ';' getrennt
    std::unique_ptr<RouteRunner> route;  // nur mit Route (A-04) und Startpose
    WallResetHook wall;                  // D-21: Routen-Befehl wall_reset (Localization, Distanzsensoren)
    std::optional<DistanceModel> dist;   // D-21: nur mit sensoren.distanz.aktiv
    // D-27: eigenes Modell nur für die Logspalten d_*_in, mit eigenem Zufallsstrom. Würde das Log aus `dist` lesen, ändert
    // jede Zeile dessen Strom, und wall_reset (und damit alle v1-Spalten) bekäme andere Messwerte.
    std::optional<DistanceModel> log_dist;
    std::unique_ptr<frostbyte::MclLocalizer<kSimParticles>>
        mcl;                 // D-22: nur mit sensoren.mcl.aktiv (Heap ist in der Simulation ok)
    std::string route_step;  // Stand beim letzten Steuertakt
    bool wall_contact = false;
    bool robot_contact = false;
    bool height_over = false;  // SG3 gerade überschritten (SIM-32)
    int wall_free_steps = 0;
    int robot_free_steps = 0;

    void add_event(const std::string& e) {
        if (!events.empty())
            events += ';';
        events += e;
    }
    double dist_in() const { return (drive->links_in() + drive->rechts_in()) / 2.0; }
    double speed_in_s() const { return (drive->links_in_s() + drive->rechts_in_s()) / 2.0; }
    Box box() const {
        const Pose p = drive->pose();
        return Box{p.x_in, p.y_in, setup.length_in, setup.width_in, p.h_deg};
    }
};

// Ein Kontakt beginnt mit Ereignis und Zähler einmal und endet erst nach so vielen Schritten ohne Berührung
// (schiebende Roboter berühren sich sonst bei jeder Auflösung neu).
constexpr int contact_release_steps = 50;

// Gibt true zurück, wenn der Kontakt in diesem Schritt neu begonnen hat.
bool track_contact(bool touching, bool& flag, int& free_steps) {
    if (touching) {
        free_steps = 0;
        if (!flag) {
            flag = true;
            return true;
        }
    } else if (flag && ++free_steps >= contact_release_steps) {
        flag = false;
        free_steps = 0;
    }
    return false;
}

// Goals aus field.json als Anfangszustand des Spielzustands (leere Stapel). Zone aus dem Quadranten (RED_*, BLUE_*,
// MIDFIELD), nicht aus typ. Der Toggle-Anfangszustand steht nicht in field.json: Annahme spiel.toggle_anfang.
void add_route_goals(const Json& params, const Json& field, GameSetup& g) {
    load_game_params(params, g);
    const std::string toggle_start = params.at("spiel").at("toggle_anfang").as_string();
    if (toggle_start != "zielfarbe" && toggle_start != "neutral")
        throw std::runtime_error("sim_params spiel.toggle_anfang: 'zielfarbe' oder 'neutral' erwartet");
    const Json& goals = field.at("goals");
    std::vector<std::string> goal_quadrants;
    for (std::size_t i = 0; i < goals.size(); ++i) {
        const Json& j = goals[i];
        const std::string q = j.at("quadrant").as_string();
        GoalState s;
        if (q.rfind("RED_", 0) == 0)
            s.zone = Zone::red_quadrant;
        else if (q.rfind("BLUE_", 0) == 0)
            s.zone = Zone::blue_quadrant;
        else if (q == "MIDFIELD")
            s.zone = Zone::midfield;
        else
            throw std::runtime_error("field.json goals: Quadrant '" + q + "' unbekannt");
        if (toggle_start == "zielfarbe" && s.zone != Zone::midfield)
            s.toggle = s.zone == Zone::red_quadrant ? ToggleColor::red : ToggleColor::blue;
        g.goals.push_back(std::move(s));
        g.goal_names.push_back(j.at("id").as_string());
        goal_quadrants.push_back(q);
    }
    // Toggles (SIM-23): ein Toggle setzt die Goals seines Quadranten auf seine Zielfarbe.
    if (const Json* toggles = field.find("toggles")) {
        for (std::size_t i = 0; i < toggles->size(); ++i) {
            const Json& j = (*toggles)[i];
            const std::string color = j.at("zielfarbe").as_string();
            if (color != "red" && color != "blue")
                throw std::runtime_error("field.json toggles: zielfarbe '" + color + "' unbekannt (red oder blue)");
            ToggleSpec t;
            t.name = j.at("id").as_string();
            t.x_in = j.at("x_in").as_number();
            t.y_in = j.at("y_in").as_number();
            t.color = color == "red" ? ToggleColor::red : ToggleColor::blue;
            for (std::size_t k = 0; k < goal_quadrants.size(); ++k)
                if (goal_quadrants[k] == j.at("quadrant").as_string())
                    t.goals.push_back(static_cast<int>(k));
            if (t.goals.empty())
                throw std::runtime_error("field.json toggles: " + t.name + ": kein Goal im Quadranten");
            g.toggles.push_back(std::move(t));
        }
    }
    if (g.goals.empty())
        throw std::runtime_error("field.json: Routen mit cycle/intake brauchen Goals");
}

// Hindernisse für den Strahl eines Distanzsensors: stehende Feldobjekte und der andere Roboter (wahre Lage).
void distance_scene(const ObjectField& objects, const RobotRun& other, std::vector<Circle>& circles,
                    std::vector<Box>& boxes) {
    for (const FieldObject& o : objects.objects())
        if (o.standing && !o.taken)
            circles.push_back(Circle{o.x_in, o.y_in, o.r_in});
    if (other.drive) {
        const Pose op = other.drive->pose();
        boxes.push_back(Box{op.x_in, op.y_in, other.setup.length_in, other.setup.width_in, op.h_deg});
    }
}

}  // namespace

SimConfig load_config(const std::string& params_path, const std::string& field_path, const std::string& robot_a_route,
                      const std::string& robot_b_route, const std::string& noise_profile) {
    const Json params = load_json_file(params_path);
    const Json field = load_json_file(field_path);
    const Json& welt = params.at("welt");

    SimConfig cfg;
    cfg.noise_profile = noise_profile;
    cfg.schritt_ms = positive_ms(welt, "schritt_ms");
    cfg.steuer_ms = positive_ms(welt, "steuer_ms");
    cfg.log_ms = positive_ms(welt, "log_ms");
    if (cfg.steuer_ms % cfg.schritt_ms != 0 || cfg.log_ms % cfg.schritt_ms != 0)
        throw std::runtime_error("sim_params welt: steuer_ms und log_ms müssen Vielfache von schritt_ms sein");
    if (match_ms % cfg.log_ms != 0)
        throw std::runtime_error("sim_params welt: log_ms muss die Matchdauer (" + std::to_string(match_ms) +
                                 " ms) ohne Rest teilen");
    cfg.field_in = field.at("feld_in").as_number();
    cfg.game.midfield = load_midfield(field);

    std::optional<RouteNames> names;  // erst, wenn eine Route Zeilen hat (field_min.json u. ä. haben nicht alle Blöcke)
    cfg.points = load_field_points(field);
    cfg.objects = load_field_objects(params, field);
    const auto robot = [&](const char* name, RouteRobot self, const char* start_id, const std::string& route) {
        RobotSetup r;
        r.name = name;
        r.self = self;
        r.start = start_pose(field, start_id);
        r.route = load_route(route);
        if (!r.route.empty()) {
            std::string text;
            for (const std::string& line : r.route)
                text += line + '\n';
            if (!names)
                names = route_names_from_field(field_path);
            RouteResult parsed = parse_route(text, *names);
            if (!parsed.ok())
                throw std::runtime_error(route + ": " + parsed.error);
            // Der Parser kennt den Roboter nicht (ADR-023): toggle gibt es nur am Roboter B.
            for (const RouteCmd& c : parsed.cmds)
                if (c.op == RouteOp::toggle && self != RouteRobot::robot_b)
                    throw std::runtime_error(route + ": Zeile " + std::to_string(c.line) +
                                             ": toggle gibt es nur am Roboter B");
            r.cmds = std::move(parsed.cmds);
        }
        r.drive = load_drive_params(params, name);
        r.sensors = load_sensor_params(params, name, cfg.noise_profile);
        // Fusionswerte wie am Roboter (D-20). Der Schalter bleibt in sim_params.json und hängt nicht an sensors.has_gps
        // (beide Roboter haben heute kein GPS; die Sim-Zahlen aus SIM-44/SIM-46 setzen die Fusion voraus).
        r.sensors.fusion.params = self == RouteRobot::robot_a ? config::robot_a::localization.gps.fusion
                                                              : config::robot_b::localization.gps.fusion;
        r.faults = load_fault_params(params, name, cfg.schritt_ms);
        const Json& umriss = params.at("roboter").at(name).at("umriss_in");
        r.length_in = umriss.at("laenge").as_number();
        r.width_in = umriss.at("breite").as_number();
        return r;
    };
    cfg.robot_a = robot("robot_a", RouteRobot::robot_a, "START_ROBOT_A", robot_a_route);
    cfg.robot_b = robot("robot_b", RouteRobot::robot_b, "START_ROBOT_B", robot_b_route);
    // Spielzustand (SIM-22, ADR-032) nur, wenn eine Route Aufnahme oder Zyklen hat und das Feld Goals kennt: sonst bleiben
    // intake/cycle Platzhalter und sim_params.json braucht weder ereignisse noch spiel.
    const auto uses_game = [](const RobotSetup& r) {
        for (const RouteCmd& c : r.cmds)
            if (c.op == RouteOp::cycle || c.op == RouteOp::intake)
                return true;
        return false;
    };
    if (uses_game(cfg.robot_a) || uses_game(cfg.robot_b))
        add_route_goals(params, field, cfg.game);
    return cfg;
}

std::vector<std::string> load_route(const std::string& path) {
    if (path.empty())
        return {};  // keine Route (z. B. frostbyte_sim --demo)
    std::ifstream in(path, std::ios::binary);
    if (!in)
        throw std::runtime_error("Route nicht lesbar: " + path);
    std::vector<std::string> lines;
    std::string line;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r')
            line.pop_back();
        const auto first = line.find_first_not_of(" \t");
        if (first == std::string::npos || line[first] == '#')
            continue;
        lines.push_back(line.substr(first));
    }
    return lines;
}

RunResult run_match(const SimConfig& cfg, std::uint64_t seed, std::ostream& robot_a_csv, std::ostream& robot_b_csv) {
    Rng rng(seed);  // leitet je Roboter einen eigenen Seed für die Sensormodelle ab
    RobotLog robot_a_log(cfg.robot_a, seed, cfg.build, robot_a_csv);
    RobotLog robot_b_log(cfg.robot_b, seed, cfg.build, robot_b_csv);
    RobotRun runs[2] = {RobotRun(cfg.robot_a, rng.next()), RobotRun(cfg.robot_b, rng.next())};
    RobotLog* logs[2] = {&robot_a_log, &robot_b_log};
    // Eigene Zufallsströme des Spiels, nach den Sensor-Seeds gezogen: die Posen bleiben mit und ohne Spielzustand gleich.
    ObjectField objects = cfg.objects;  // Zustand der Objekte gehört zum Lauf, cfg bleibt unverändert
    std::optional<Game> game;
    if (cfg.game.enabled()) {
        const std::uint64_t seed_robot_a = rng.next();
        const std::uint64_t seed_robot_b = rng.next();
        game.emplace(cfg.game, seed_robot_a, seed_robot_b, match_ms);
    }

    RunResult result;
    // Ohne Startpose kein Fahrmodell: es gibt nichts, wovon die wahre Pose ausgehen koennte.
    for (RobotRun& r : runs) {
        const RobotSetup& s = r.setup;
        if (!s.start)
            continue;
        r.drive.emplace(s.drive, *s.start);
        // Fehlerquellen (SIM-50): alle 0 = aus, dann ändert sich nichts (kein Zufall gezogen, keine Warteschlange).
        const double asym = draw_asymmetry(s.faults.asymmetrie, r.sensor_seed);
        if (asym != 0.0)
            r.drive->set_side_gain(1.0 + asym, 1.0 - asym);
        if (s.faults.akku_einbruch_V_pro_V > 0.0)  // SIM-53
            r.drive->set_battery_sag(s.faults.akku_einbruch_V_pro_V);
        if (s.faults.dreh_reibung_V > 0.0)
            r.drive->set_turn_friction(s.faults.dreh_reibung_V);
        if (s.faults.totzeit_ms > 0)
            r.delay.assign(static_cast<std::size_t>(s.faults.totzeit_ms / cfg.schritt_ms), RobotRun::Delayed{});
        OdometryParams odo_p = s.sensors.odometry;
        odo_p.resolution_in = s.faults.encoder_aufloesung_in;
        ImuParams imu_p = s.sensors.imu;
        imu_p.resolution_deg = s.faults.imu_aufloesung_deg;
        r.odo.emplace(odo_p, s.sensors.noise_scale, r.sensor_seed);
        r.imu.emplace(imu_p, s.sensors.noise_scale, r.sensor_seed);
        r.gps.emplace(s.sensors.gps, s.sensors.noise_scale, r.sensor_seed);
        r.est = *s.start;  // der Roboter kennt seine Startpose
        r.odo_pose = *s.start;
        if (s.sensors.localization.enabled) {
            // D-25: Localization wie am Roboter; GPS läuft dann darin (kein zweiter Fusionspfad).
            LocalizationSimParams lp = s.sensors.localization;
            lp.drive_encoder.resolution_in = s.faults.encoder_aufloesung_in;
            lp.imu2.imu.resolution_deg = s.faults.imu_aufloesung_deg;
            r.loc_sensors.emplace(lp, odo_p, s.sensors.noise_scale, r.sensor_seed);
            const frostbyte::LocalizationConfig& robot_loc =
                s.self == RouteRobot::robot_a ? config::robot_a::localization : config::robot_b::localization;
            r.loc.emplace(sim_localization_config(robot_loc, lp, s.drive.spurbreite_in, s.sensors.fusion.enabled,
                                                  cfg.steuer_ms / 1000.0));
            if (!r.loc->ready())
                throw std::runtime_error("lokalisierung: Localization nicht bereit (config/ und sim_params prüfen)");
            r.loc->request_reset(frostbyte::Pose{s.start->x_in, s.start->y_in, s.start->h_deg});
            r.loc_truth = *s.start;
        } else if (s.sensors.fusion.enabled) {
            r.fusion.emplace(s.sensors.fusion.params);
        }
        // SG3 (Höhe) prüft die Schleife unten in jedem Schritt aus dem Lift-Winkel (SIM-32); beim Start steht der Lift unten.
        RobotRuleState rs;
        rs.length_in = s.length_in;
        rs.width_in = s.width_in;
        for (const RuleViolation& v : check_rules(rs)) {
            r.add_event("RULE:" + v.rule);
            ++result.rule_violations;
        }
    }
    // Routen (A-04): ein Spieler je Roboter mit Startpose; beide teilen den Signalbus. Handsteuerung und Regelung gehen vor.
    SignalBus bus;
    for (RobotRun& r : runs)
        if (r.drive && !r.setup.cmds.empty() && !r.setup.closed_loop) {
            r.route = std::make_unique<RouteRunner>(r.setup.cmds, cfg.points, bus, r.setup.self, r.setup.control,
                                                    game ? &*game : nullptr,
                                                    FloorObjects{&objects, r.setup.length_in, r.setup.width_in});
            // D-21: wall_reset braucht Localization (sensoren.lokalisierung.aktiv) und das Distanz-Sensormodell
            // (sensoren.distanz.aktiv). Der Strahl sieht Wände, stehende Feldobjekte und den anderen Roboter (wahre Lage).
            r.wall.loc = r.loc ? &*r.loc : nullptr;
            const DistanceConfig& robot_dist =
                r.setup.self == RouteRobot::robot_a ? config::robot_a::distance : config::robot_b::distance;
            r.wall.cfg = sim_distance_config(robot_dist, r.setup.sensors.distance);
            r.wall.half_field_in = cfg.field_in / 2.0;
            if (r.setup.sensors.distance.enabled) {
                r.dist.emplace(r.setup.sensors.distance, r.setup.sensors.noise_scale, r.sensor_seed);
                RobotRun* self = &r;
                const RobotRun* other = &r == &runs[0] ? &runs[1] : &runs[0];
                const double half_in = cfg.field_in / 2.0;
                r.wall.present = [self](DistanceSide side) { return self->dist->present(side); };
                r.wall.read = [self, other, half_in, &objects](DistanceSide side) {
                    std::vector<Circle> circles;
                    std::vector<Box> boxes;
                    distance_scene(objects, *other, circles, boxes);
                    return self->dist->measure(side, self->drive->pose(), half_in, circles, boxes);
                };
            }
            r.route->set_wall_hook(&r.wall);
            if (r.setup.sensors.mcl_enabled) {
                // D-22: Partikelfilter wie am Roboter (config/ mcl), nur der Schalter kommt aus sim_params.json.
                if (!r.loc || !r.dist)
                    throw std::runtime_error("mcl: braucht sensoren.lokalisierung.aktiv und sensoren.distanz.aktiv");
                frostbyte::MclConfig mc =
                    r.setup.self == RouteRobot::robot_a ? config::robot_a::mcl : config::robot_b::mcl;
                mc.enabled = true;
                if (!frostbyte::mcl_config_valid(mc))
                    throw std::runtime_error("mcl: config/ mcl ungueltig");
                r.mcl = std::make_unique<frostbyte::MclLocalizer<kSimParticles>>(mc, r.sensor_seed ^ 0x4D434C4D434CULL);
            }
        }
    // D-27: Log-Messungen der Distanzsensoren, eigener Zufallsstrom (Salt), damit wall_reset unverändert bleibt.
    for (RobotRun& r : runs)
        if (cfg.log_distance && r.drive && r.setup.sensors.distance.enabled)
            r.log_dist.emplace(r.setup.sensors.distance, r.setup.sensors.noise_scale, r.sensor_seed ^ 0x27D0A11CE5ull);
    const double dt_s = cfg.schritt_ms / 1000.0;
    const auto truth_of = [](const RobotRun& r) {
        return r.drive ? std::optional<Pose>(r.drive->pose()) : std::nullopt;
    };

    // Zeit als ganzzahlige ms; t_s wird pro Zeile neu berechnet, nie aufaddiert.
    // Je ms: Steuerung (auf ihrem Raster), Befehle, Log des Zustands bei t_ms, dann Physik t_ms -> t_ms + schritt_ms.
    for (int t_ms = 0; t_ms <= match_ms; t_ms += cfg.schritt_ms) {
        // Steuerung zuerst (sie ändert weder Spannungen der Handsteuerung noch Ereignisse), damit closed_loop im selben ms wirkt.
        if (t_ms % cfg.steuer_ms == 0) {
            ++result.control_ticks;
            for (RobotRun& r : runs) {
                if (!r.drive)
                    continue;
                if (r.loc) {
                    // D-25: Sensormodelle -> LocalizationInputs -> Localization (IMU einmal je Takt gemessen).
                    const Pose truth = r.drive->pose();
                    r.loc_sensors->step(r.loc_truth, truth, r.drive->links_in() - r.loc_left_in,
                                        r.drive->rechts_in() - r.loc_right_in);
                    r.loc_truth = truth;
                    r.loc_left_in = r.drive->links_in();
                    r.loc_right_in = r.drive->rechts_in();
                    const double h_deg = r.imu->measure_deg(truth.h_deg, t_ms / 1000.0);
                    r.loc_sensors->measure_imu2(truth.h_deg, t_ms / 1000.0);
                    GpsReading reading;
                    if (r.setup.sensors.fusion.enabled) {
                        r.gps_sample = r.gps->measure(truth.x_in, truth.y_in, truth.h_deg, r.speed_in_s());
                        reading = GpsReading{r.gps_sample.valid, r.gps_sample.x_in, r.gps_sample.y_in,
                                             r.gps_sample.heading_deg, r.gps_sample.error_in};
                    }
                    r.loc->update(r.loc_sensors->inputs(h_deg, reading, t_ms / 1000.0));
                    if (r.mcl) {
                        frostbyte::MclMounts mounts;
                        for (int i = 0; i < frostbyte::kDistanceSides; ++i)
                            mounts[i] = r.wall.cfg.mount[i];
                        RobotRun* self = &r;
                        r.mcl->step(*r.loc, mounts, r.wall.half_field_in, [self] {
                            frostbyte::MclReadings rd{};
                            for (int i = 0; i < frostbyte::kDistanceSides; ++i)
                                if (self->wall.present(static_cast<DistanceSide>(i)))
                                    rd[i] = self->wall.read(static_cast<DistanceSide>(i));
                            return rd;
                        });
                    }
                    const frostbyte::Pose& lp = r.loc->pose();
                    r.est = Pose{lp.x_in, lp.y_in, lp.heading_deg};
                } else {
                    const double d = r.dist_in();
                    r.odo->step(d - r.last_dist_in);
                    r.last_dist_in = d;
                    const double step_in = r.odo->measured_in() - r.last_measured_in;
                    r.last_measured_in = r.odo->measured_in();
                    const double h_deg = r.imu->measure_deg(r.drive->pose().h_deg, t_ms / 1000.0);
                    const double h_rad = h_deg * pi / 180.0;
                    r.odo_pose = Pose{r.odo_pose.x_in + step_in * std::cos(h_rad),
                                      r.odo_pose.y_in + step_in * std::sin(h_rad), h_deg};
                    if (r.fusion) {
                        // GPS in jedem Steuertakt (nicht nur beim Logschritt); das Log zeigt dieselbe Messung.
                        const Pose p = r.drive->pose();
                        r.gps_sample = r.gps->measure(p.x_in, p.y_in, p.h_deg, r.speed_in_s());
                        const GpsReading reading{r.gps_sample.valid, r.gps_sample.x_in, r.gps_sample.y_in,
                                                 r.gps_sample.heading_deg, r.gps_sample.error_in};
                        const frostbyte::Pose f =
                            r.fusion->update(frostbyte::Pose{r.odo_pose.x_in, r.odo_pose.y_in, r.odo_pose.h_deg},
                                             reading, step_in / (cfg.steuer_ms / 1000.0));
                        r.gps_events.observe(r.fusion->last_result());
                        r.est = Pose{f.x_in, f.y_in, f.heading_deg};
                    } else {
                        r.est = r.odo_pose;
                    }
                }
                if (r.setup.closed_loop) {
                    r.held_cmd = r.setup.closed_loop(t_ms, *r.est);
                } else if (r.route) {
                    r.held_cmd = r.route->step(t_ms, *r.est, r.drive->pose());
                    r.held_brake = r.route->brake_requested();
                    r.route_step = r.route->step_text();
                    for (const std::string& t : r.wall.tokens)  // D-21: Ergebnis des Wand-Resets
                        r.add_event(t);
                    r.wall.tokens.clear();
                }
            }
        }
        double volts[2][2] = {{0.0, 0.0}, {0.0, 0.0}};  // ohne Regler und Handsteuerung 0 V (Haftreibung hält)
        bool brake[2] = {false, false};                 // D-16: Bremswunsch (nur Route, nur wenn drive_brake != off)
        for (int i = 0; i < 2; ++i) {
            RobotRun& r = runs[i];
            if (!r.drive || (!r.setup.closed_loop && !r.route && !r.setup.open_loop))
                continue;
            const auto cmd = (r.setup.closed_loop || r.route) ? r.held_cmd : r.setup.open_loop(t_ms);
            volts[i][0] = cmd.first;
            volts[i][1] = cmd.second;
            brake[i] =
                r.route && !r.setup.closed_loop && r.held_brake && r.setup.control.drive_brake != DriveBrake::off;
            if (t_ms >= match_ms) {  // Matchende 0:00: alle Motoren Halt, sonst Regelverstoß
                if (!motors_stopped({cmd.first, cmd.second})) {
                    r.add_event("RULE:MOTORS_END");
                    ++result.rule_violations;
                }
                volts[i][0] = volts[i][1] = 0.0;
            }
        }
        // Totzeit (SIM-50): wirksam ist die Spannung von vor totzeit_ms. Bei 0:00 trotzdem 0 V (Spielregel).
        for (int i = 0; i < 2; ++i) {
            RobotRun& r = runs[i];
            if (!r.delay.empty()) {
                const RobotRun::Delayed now{volts[i][0], volts[i][1], brake[i]};
                volts[i][0] = r.delay[r.delay_pos].links_V;
                volts[i][1] = r.delay[r.delay_pos].rechts_V;
                brake[i] = r.delay[r.delay_pos].brake;
                r.delay[r.delay_pos] = now;
                r.delay_pos = (r.delay_pos + 1) % r.delay.size();
            }
            if (t_ms >= match_ms) {
                volts[i][0] = volts[i][1] = 0.0;
                brake[i] = false;  // 0:00 wie vor D-16: 0 V (RuleGuard bremst am Roboter ohnehin alles)
                result.effective_volts_at_end =
                    std::max({result.effective_volts_at_end, std::abs(volts[i][0]), std::abs(volts[i][1])});
            }
        }

        if (game) {
            game->step(t_ms);
            for (int i = 0; i < 2; ++i)
                for (const std::string& e : game->take_events(i, t_ms))
                    runs[i].add_event(e);
            // SG3 in jedem Schritt (SIM-32): ein Ereignis je Überschreitung, nicht je Schritt. Ohne Höhentabelle nichts.
            for (int i = 0; i < 2; ++i) {
                const std::optional<double> h = game->lift_height_in(i);
                if (!h)
                    continue;
                RobotRun& r = runs[i];
                RobotRuleState rs;
                rs.height_in = *h;
                bool over = false;
                for (const RuleViolation& v : check_rules(rs))
                    over = over || v.rule == "SG3";
                if (over && !r.height_over) {
                    r.add_event("RULE:SG3");
                    ++result.rule_violations;
                }
                r.height_over = over;
            }
        }
        if (t_ms % cfg.log_ms == 0) {
            int mid = 0;
            if (game) {
                std::vector<Box> boxes;
                for (const RobotRun& r : runs)
                    if (r.drive)
                        boxes.push_back(r.box());
                mid = robots_in_midfield(cfg.game.midfield, boxes);
            }
            for (int i = 0; i < 2; ++i) {
                RobotRun& r = runs[i];
                if (r.drive && !r.fusion && !(r.loc && r.setup.sensors.fusion.enabled)) {
                    const Pose p = r.drive->pose();
                    r.gps_sample = r.gps->measure(p.x_in, p.y_in, p.h_deg, r.speed_in_s());
                }
                if (r.loc) {  // D-25: Token wie record_with_localization (IMU:SINGLE, ODO:SINGLE, ODO:SUSPECT, ODO:FALLBACK, GPS), Zeile gelingt immer
                    if (const char* t = r.loc->pending_imu_event())
                        r.add_event(t);
                    if (const char* t = r.loc->pending_parallel_event())
                        r.add_event(t);
                    if (const char* t = r.loc->pending_suspect_event())
                        r.add_event(t);
                    if (const char* t = r.loc->pending_event())
                        r.add_event(t);
                    if (const char* t = r.loc->pending_gps_event())
                        r.add_event(t);
                    r.loc->clear_event();
                } else if (const char* gps_token = r.gps_events.pending()) {  // GPS-Token zuletzt (D-20)
                    r.add_event(gps_token);
                    r.gps_events.clear();
                }
                DistanceCols dist_cols;
                if (r.log_dist) {
                    std::vector<Circle> circles;
                    std::vector<Box> boxes;
                    distance_scene(objects, runs[1 - i], circles, boxes);
                    for (int side = 0; side < kDistanceSides; ++side) {
                        const auto side_id = static_cast<DistanceSide>(side);
                        if (!r.log_dist->present(side_id))
                            continue;
                        const hal::DistanceReading m =
                            r.log_dist->measure(side_id, r.drive->pose(), cfg.field_in / 2.0, circles, boxes);
                        if (m.valid)
                            dist_cols.d_in[side] = m.distance_in;
                    }
                }
                logs[i]->row(t_ms, truth_of(r), r.est, r.drive ? &r.gps_sample : nullptr, r.events, r.route_step,
                             game ? std::optional<GameCols>(GameCols{game->score(mid), game->cups(i), game->pins(i),
                                                                     game->lift_deg(i), game->lift_set_deg(i)})
                                  : std::nullopt,
                             dist_cols);
                r.events.clear();
            }
            ++result.log_rows;
        }

        for (int i = 0; i < 2; ++i)
            if (runs[i].drive)
                runs[i].drive->step(dt_s, volts[i][0], volts[i][1],
                                    brake[i] ? runs[i].setup.control.drive_brake : DriveBrake::off);

        // Kollisionen: Roboter untereinander (je zur Hälfte auseinander), dann Feldrand.
        if (runs[0].drive && runs[1].drive) {
            const auto mtv = penetration(runs[0].box(), runs[1].box());
            if (mtv) {
                const Pose a = runs[0].drive->pose();
                const Pose b = runs[1].drive->pose();
                runs[0].drive->set_position(a.x_in + mtv->x_in / 2.0, a.y_in + mtv->y_in / 2.0);
                runs[1].drive->set_position(b.x_in - mtv->x_in / 2.0, b.y_in - mtv->y_in / 2.0);
            }
            const bool began0 = track_contact(mtv.has_value(), runs[0].robot_contact, runs[0].robot_free_steps);
            const bool began1 = track_contact(mtv.has_value(), runs[1].robot_contact, runs[1].robot_free_steps);
            if (began0)
                runs[0].add_event("COLLISION:" + runs[1].setup.name);
            if (began1)
                runs[1].add_event("COLLISION:" + runs[0].setup.name);
            if (began0)
                ++result.robot_contacts;
        }
        // Feldobjekte: erst umstoßen, dann schieben (SIM-30); Roboter weicht um seinen Anteil.
        for (RobotRun& r : runs) {
            if (!r.drive)
                continue;
            const ObjectContact oc = objects.step(r.box(), cfg.field_in);
            for (const std::string& id : oc.toppled) {
                r.add_event("TOPPLED:" + id);
                ++result.object_topples;
            }
            if (oc.robot_shift.x_in != 0.0 || oc.robot_shift.y_in != 0.0) {
                r.drive->displace(oc.robot_shift.x_in, oc.robot_shift.y_in);
            }
        }
        for (RobotRun& r : runs) {
            if (!r.drive)
                continue;
            const Vec2 push = push_inside_field(r.box(), cfg.field_in);
            const bool wall = push.x_in != 0.0 || push.y_in != 0.0;
            if (wall) {
                const Pose p = r.drive->pose();
                r.drive->set_position(p.x_in + push.x_in, p.y_in + push.y_in);
            }
            if (track_contact(wall, r.wall_contact, r.wall_free_steps)) {
                r.add_event("COLLISION:wall");
                ++result.wall_contacts;
            }
        }
    }
    for (const FieldObject& o : objects.objects())
        result.object_picks += o.taken ? 1 : 0;
    return result;
}

}  // namespace frostbyte::sim
