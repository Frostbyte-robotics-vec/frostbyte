#include "main.h"

#include "config/field_size.hpp"
#include "config/robot.hpp"
#include "control/motion_controller.hpp"
#include "control/tuning_store.hpp"
#include "core/control_loop.hpp"
#include "core/logger.hpp"                      // Log v1: Schlange Steuer-Task -> Logger-Task -> SD (F-05, ADR-047)
#include "estimation/localization.hpp"          // Pose je Takt (D-18)
#include "hal/pros/pros_controller_input.hpp"   // Sticks und Tasten (D-33)
#include "hal/pros/pros_controller_output.hpp"  // Vibration und Anzeige am Controller (C-04)
#include "hal/pros/pros_log_sink.hpp"           // Log-Datei auf der SD-Karte (F-05)
#include "hal/pros/pros_storage.hpp"            // SD-Karte fuer die Tuning-Werte (D-06)
#include "lemlib/api.hpp"  // prueft nur, dass LemLib einbindbar ist; Aufrufe erst hinter hal/ (ADR-001)
#include "lemlib_regulator.hpp"
#include "link_comms.hpp"
#include "link_test.hpp"
#include "localization_devices.hpp"  // Sensoren der Lokalisierung aus config/ (D-30)
#include "match/controller_feedback.hpp"
#include "match/driver_drive.hpp"
#include "match/routine_screen.hpp"
#include "port_check.hpp"
#include "util/build_info.hpp"
#include "util/guarded_output.hpp"
#include "util/health_drive.hpp"
#include "util/health_log.hpp"
#include "util/health_monitor.hpp"
#include "util/rule_guard.hpp"
#include "util/run_clock.hpp"

static_assert(!(config::port_check_enabled && config::link_test_enabled),
              "Pruefprogramme (F-03, L-01) nie gleichzeitig");
static_assert(!(config::link_enabled && (config::link_test_enabled || config::port_check_enabled)),
              "Funk im Match (L-02) nie zusammen mit einem Pruefprogramm: gleicher Funk-Port");

namespace {

constexpr std::uint32_t control_period_ms = 10;
constexpr std::uint32_t display_period_ms = 200;
constexpr std::uint32_t feedback_period_ms = 50;  // F-06: Warnung am Controller in <= 200 ms (test_health_monitor.cpp)
constexpr std::uint32_t menu_period_ms = 100;
constexpr std::uint32_t logger_period_ms = 50;  // docs/plan.md: Logger-Task 50 ms, niedrige Prioritaet
constexpr std::uint32_t health_period_ms =
    50;  // plan.md nennt 100 ms; 50 ms, damit Warnung am Controller <= 200 ms (ADR-048)

// Alles statisch: der Steuer-Task legt nach dem Start nichts an.
frostbyte::PhaseFlag g_phase;
frostbyte::SharedCycleStats g_cycle_stats;

// Health (F-06, ADR-048): der Health-Task prueft alle 50 ms Motoren, Akku und die Takt-Warnung und veroeffentlicht die
// wichtigste Warnung; der Controller-Task zeigt sie.
// Der Steuer-Task schreibt jeden Wechsel ins Log (Feld event, F-11). Die Antriebsmotoren meldet initialize() einzeln an
// (F-19), sobald config::drive_motor vollstaendig ist; die Mechanismen folgen mit ihren Ports (M-12, M-13).
// Schwellen: config::health (TODO(HW) dort).
frostbyte::HealthMonitor<frostbyte::health_motor_capacity> g_health(config::health);
frostbyte::SharedHealth g_health_status;

// Bewegung (D-05, ADR-017): eigener Pid wie in der Simulation; lemlib::PID nur, wenn config es verlangt (Vergleich D-07).
// Der Steuer-Task ruft g_motion.update() auf, sobald Pose (F-05) und Routen (A-03) da sind.
frostbyte::Pid g_lat_pid(config::lateral_pid);
frostbyte::Pid g_ang_pid(config::angular_pid);
frostbyte::LemlibRegulator g_lat_lemlib(config::lateral_pid, control_period_ms / 1000.0);
frostbyte::LemlibRegulator g_ang_lemlib(config::angular_pid, control_period_ms / 1000.0);
frostbyte::Regulator& lateral_regulator() {
    if constexpr (config::motion_uses_lemlib_pid)
        return g_lat_lemlib;
    return g_lat_pid;
}
frostbyte::Regulator& angular_regulator() {
    if constexpr (config::motion_uses_lemlib_pid)
        return g_ang_lemlib;
    return g_ang_pid;
}
frostbyte::MotionController g_motion(config::motion, lateral_regulator(), angular_regulator());

// Tuning (D-06, ADR-020): nur mit config::tuning_enabled und eigenem Pid. Die Werte werden einmal in initialize() von der
// SD-Karte gelesen. TODO(D-09): TuningMode im Steuer-Task mit dem Controller fuettern, take_save_request() im niedrig
// priorisierten Task mit save_tuning() beantworten und take_event() ins Log schreiben (braucht Logger F-05); Fahrer-Aktionen sperren.
frostbyte::hal::ProsStorage g_tuning_store("/usd/tuning.txt");

// Routinenmenue (A-11, ADR-030): Auswahl auf der SD-Karte, geladen in initialize(), gespeichert nur im UI-Task (menu_task),
// nie im Steuer-Task. TODO(A-12): autonomous() liest g_routine_screen.selected() und startet die Route (braucht A-10).
frostbyte::hal::ProsStorage g_routine_store("/usd/routine.txt");
frostbyte::RoutineScreen g_routine_screen(frostbyte::make_routine_menu());

// RuleGuard (M-07, ADR-027; verdrahtet in M-10): letzter Filter vor den Motoren. Der Steuer-Task schreibt Motoren nur
// ueber guarded_write(). Restzeit: PROS kennt keine Matchzeit, RunClock zaehlt sie selbst. Besitz, Lift und Arm sind
// noch unbekannt (sichere Standardwerte in GuardInput); Lift, Arm, Claw und Intake haben noch keine Ports (TODO(HW)).
frostbyte::RuleGuard g_rule_guard(config::rule_guard);

// Fahrerfahren (D-33): Profil 0 aus config/. Gelesen und gerechnet wird nur im Steuer-Task.
frostbyte::DriverDrive g_driver(config::bindings, config::bindings_count, config::profiles, config::profile_count);

// Lokalisierung (D-18, ADR-053; D-30, ADR-060): Pose einmal je Takt aus Odometrie, optional GPS und Partikelfilter. Die
// Geraete legt initialize() aus der Port-Tabelle in config/ an; offene Ports oder Werte (NaN, Vorzeichen 0, drive_motor
// unset) lassen alles wirkungslos: dann wird nicht gerechnet. Anleitung: docs/lokalisierung.md.
frostbyte::Localization g_localization(config::localization);
frostbyte::LocalizationDevices g_loc_devices;
frostbyte::DistanceBank g_distance;  // je Takt einmal gelesen: Log und Partikelfilter
frostbyte::RobotSensors g_sensors;
// Partikelfilter (D-22): statisch (Partikel-Arrays nicht auf den Task-Stack). Fester Startwert des Zufallsgenerators.
frostbyte::MclLocalizer<config::mcl_particles> g_mcl(config::mcl, 1);
constexpr frostbyte::MclMounts mcl_mounts{
    {config::distance.mount[0], config::distance.mount[1], config::distance.mount[2], config::distance.mount[3]}};
constexpr frostbyte::LocalizationPorts loc_ports =
    frostbyte::localization_ports(config::port_expect, config::port_expect_count, config::sensors, config::drive_motor);
frostbyte::SharedLocalizationView g_loc_view;  // Stand fuer das Display
static_assert(!(config::localization_screen && config::link_enabled && config::link_selftest),
              "localization_screen und link_selftest benutzen dieselbe Display-Zeile");
// Taktzeit der Lokalisierung (GPS-Tempo-Grenze, D-20) muss zum Steuertakt passen.
static_assert(config::localization.cycle_s * 1000.0 - control_period_ms < 1e-9 &&
                  control_period_ms - config::localization.cycle_s * 1000.0 < 1e-9,
              "config::localization.cycle_s passt nicht zum Steuertakt");

// Release-Stand (L-03): Defines kommen aus dem Makefile; fehlen sie (z. B. IDE-Build), steht "?" bzw. "-" da.
#ifndef FB_VERSION
#define FB_VERSION "?"
#endif
#ifndef FB_COMMIT
#define FB_COMMIT ""
#endif
#ifndef FB_DIRTY
#define FB_DIRTY 1
#endif

// Log (F-05, ADR-047): Der Steuer-Task kopiert alle 20 ms eine Zeile in die Schlange (nie schreiben, nie blockieren),
// der Logger-Task (niedrige Prioritaet) schreibt sie auf die SD-Karte. 256 Zeilen = ca. 5 s Puffer, wenn die Karte
// stockt; danach faellt die neueste Zeile weg und die naechste meldet LOGDROP:<n>. Eine Datei je Lauf (/usd/log_NNN.csv).
// TODO(HW): Schreibpausen der SD-Karte messen (Puffer gross genug?). Gefuellt sind erst t_s, robot, cpu_ms und Phase;
// Pose, Mechanismen usw. kommen mit den Tickets, die sie im Steuer-Task berechnen (A-10, F-06).
frostbyte::hal::ProsLogSink g_log_sink;
frostbyte::Logger<256> g_log(config::robot_name, FB_COMMIT[0] ? FB_COMMIT : "-");

std::uint32_t micros_u32() { return static_cast<std::uint32_t>(pros::micros()); }

// Stand der Lokalisierung an den Anzeige-Task uebergeben (nur Zahlen kopieren, keine Ausgabe).
void publish_localization_view() {
    constexpr const char* missing = frostbyte::localization_missing(loc_ports, config::sensors, config::drive_motor);
    frostbyte::LocalizationState state = frostbyte::LocalizationState::missing_port;
    if (!missing) {
        if (!g_localization.ready())
            state = frostbyte::LocalizationState::missing_values;
        else if (!g_localization.started())
            state = frostbyte::LocalizationState::waiting;
        else
            state = g_localization.degraded() ? frostbyte::LocalizationState::fallback
                                              : frostbyte::LocalizationState::running;
    }
    g_loc_view.publish(state, missing, g_localization.pose());
}

// Ein Steuer-Task fuer alle Phasen. Die Callbacks setzen nur g_phase, damit beim Uebergang
// Autonomie -> Fahrer kein Regler neu startet. Raster in millis() mit task_delay_until (kein Drift),
// Jitter aus micros()-Abstaenden. Nach einem Ueberzug wird das Raster uebersprungen statt nachgeholt.
void control_task(void*) {
    static frostbyte::ControlLoop loop(control_period_ms, pros::millis());
    frostbyte::Phase last_phase = g_phase.get();
    std::uint32_t phase_start_ms = pros::millis();
    std::uint32_t cycle_index = 0;  // Takte seit Start, bestimmt die Logzeile alle 20 ms
    std::uint32_t last_work_us = 0;
    bool phase_changed = false;
    frostbyte::RunClock run_clock;
    static frostbyte::hal::ProsControllerInput controller_input;
    // Health-Token (F-11): nimmt die Namen aus g_health, die nach dem Start fest sind; den Stand nur aus g_health_status.
    static frostbyte::HealthLog health_log(g_log, g_health);
    while (true) {
        const std::uint32_t begin_us = micros_u32();
        loop.begin(begin_us);
        const frostbyte::Phase phase = g_phase.get();
        const bool phase_entered = phase != last_phase;  // nur in diesem Takt wahr (phase_changed wartet auf das Log)
        if (phase_entered) {
            phase_start_ms = pros::millis();
            phase_changed = true;
            // Maxima je Phase: Ausreisser beim Start (initialize, LCD) sollen den Fahrbetrieb nicht ueberdecken.
            loop.reset_stats();
            health_log.new_run();  // neue Logdatei: eine noch aktive Warnung wieder eintragen
            last_phase = phase;
        }
        // Odometrie (D-18, ADR-053): jeder Lauf (Autonomie, Fahrer; ADR-047) beginnt mit einem Reset-Wunsch, den update()
        // im ersten Takt mit gueltigen Rohwerten erfuellt (z. B. erst nach der IMU-Kalibrierung); sonst fortschreiben.
        g_distance.read();  // auch ohne Odometrie: die Werte stehen im Log (Pruefung vor der Wand, D-29)
        if (g_localization.ready() && g_loc_devices.complete(config::sensors)) {
            if (phase_entered && phase != frostbyte::Phase::Disabled)
                g_localization.request_reset(frostbyte::Pose{});  // TODO(A-12): Startpose aus der gewaehlten Route
            frostbyte::step_localization(g_localization,
                                         frostbyte::read_localization_inputs(g_loc_devices, config::localization.scale,
                                                                             config::localization.gps.mount),
                                         g_distance, g_mcl, mcl_mounts, config::field_in / 2.0);
        }
        publish_localization_view();
        if (phase != frostbyte::Phase::Disabled)
            health_log.observe(g_health_status.load());  // jeden Takt, geschrieben wird mit der naechsten Logzeile
        // Fahrbefehl (D-33), nur in der Fahrerphase; Autonomie folgt mit A-12. Motoren nie am Guard vorbei schreiben.
        const frostbyte::GuardCommand want =
            g_driver.update(phase == frostbyte::Phase::Driver, controller_input.read(), pros::millis() / 1000.0);
        frostbyte::GuardInput guard_in;
        guard_in.disabled = phase == frostbyte::Phase::Disabled;
        guard_in.remaining_s = run_clock.update(!guard_in.disabled, pros::millis());
        frostbyte::guarded_write(g_rule_guard, want, guard_in, g_sensors.output_motors());
        if (phase != frostbyte::Phase::Disabled && frostbyte::LogCadence::due(cycle_index)) {
            // Nur kopieren (ADR-047): kein Schreiben, kein Blockieren. cpu_ms ist die Rechenzeit des Vortakts.
            frostbyte::LogRecord rec;
            rec.t_s = (pros::millis() - phase_start_ms) / 1000.0;
            rec.cpu_ms = last_work_us / 1000.0;
            rec.new_run = phase_changed;  // jeder Lauf eine eigene Datei, t_s beginnt bei 0 (ADR-047)
            if (phase_changed)
                frostbyte::LogRecord::set_text(
                    rec.event, phase == frostbyte::Phase::Autonomous ? "PHASE:AUTONOMOUS" : "PHASE:DRIVER");
            g_distance.write(rec);
            // Pose und Rueckfall-Token (D-18); das Token bleibt offen, bis eine Zeile es aufgezeichnet hat (ADR-053).
            if (frostbyte::record_with_localization(health_log, rec, g_localization))
                phase_changed = false;
        }
        ++cycle_index;
        loop.end(pros::millis(), micros_u32());
        last_work_us = micros_u32() - begin_us;
        g_cycle_stats.publish(loop.stats());
        std::uint32_t base_ms = frostbyte::delay_until_base_ms(loop.wake_ms(), control_period_ms);
        pros::c::task_delay_until(&base_ms, control_period_ms);
    }
}

// Schreibt die Logzeilen auf die SD-Karte (F-05). Eigener Task mit niedriger Prioritaet: Karte und Dateisystem duerfen
// stocken, ohne den Steuer-Task zu beruehren.
void logger_task(void*) {
    std::uint32_t now_ms = pros::millis();
    while (true) {
        g_log.drain(g_log_sink);
        pros::c::task_delay_until(&now_ms, logger_period_ms);
    }
}

// Prueft alle 50 ms die Gesundheit (F-06). Mittlere Prioritaet: nur lesen und rechnen, nie Motoren bewegen.
void health_task(void*) {
    std::uint32_t now_ms = pros::millis();
    while (true) {
        frostbyte::HealthInput in;
        in.battery_v = pros::battery::get_voltage() / 1000.0;  // mV
        in.cycle_warning = g_cycle_stats.load().warning;
        g_health_status.publish(g_health.update(in));
        pros::c::task_delay_until(&now_ms, health_period_ms);
    }
}

// Zeigt die Takt-Statistik der aktuellen Phase auf dem LCD (Ablesen am Roboter; der Logger aus F-05 schreibt sie noch nicht ins Log).
// Eigener Task mit niedriger Prioritaet: die Ausgabe bleibt aus dem Steuer-Task heraus. Liest nur, setzt nie zurueck.
void display_task(void*) {
    std::uint32_t now_ms = pros::millis();
    while (true) {
        if constexpr (config::link_enabled && config::link_selftest) {
            // Hardware-Pruefung L-02: Link-Stand statt Takt-Statistik (Zeilen 2/3).
            const frostbyte::LinkSnapshot l = frostbyte::link_shared().snapshot(pros::millis());
            if (l.valid) {
                pros::lcd::print(2, "link %s offen %u ack %lu exp %lu", l.connected ? "UP" : "weg",
                                 static_cast<unsigned>(l.pending), static_cast<unsigned long>(l.acked),
                                 static_cast<unsigned long>(l.expired));
                pros::lcd::print(3, "ping_test %s in %lu schlecht %lu", l.selftest_seen ? "gesehen" : "nein",
                                 static_cast<unsigned long>(l.frames_in), static_cast<unsigned long>(l.frames_bad));
            }
        } else {
            const frostbyte::CycleStatsView v = g_cycle_stats.load();
            if constexpr (config::localization_screen) {
                char line[40];
                frostbyte::localization_status_text(g_loc_view.load(), line, sizeof line);
                pros::lcd::print(2, "%s", line);
            } else {
                pros::lcd::print(2, "jitter max %lu us", static_cast<unsigned long>(v.jitter_max_us));
            }
            pros::lcd::print(3, "cpu max %lu us  ueberzuege %lu", static_cast<unsigned long>(v.work_max_us),
                             static_cast<unsigned long>(v.overruns));
        }
        pros::c::task_delay_until(&now_ms, display_period_ms);
    }
}

// Routinenmenue auf den LCD-Zeilen 4..7 (Zeile 1..3 gehoeren Name und Takt-Anzeige). Die drei Tasten des Brain-Displays
// waehlen (links/rechts) und speichern (Mitte). Waehrend der Autonomie gesperrt; sonst (auch ohne Field Control) bedienbar.
// TODO(HW): am Brain pruefen, ob read_buttons() links/Mitte/rechts so liefert (LCD_BTN_LEFT=4, CENTER=2, RIGHT=1).
void menu_task(void*) {
    std::uint32_t now_ms = pros::millis();
    while (true) {
        const std::uint8_t b = pros::lcd::read_buttons();
        const frostbyte::Buttons buttons{(b & LCD_BTN_LEFT) != 0, (b & LCD_BTN_CENTER) != 0, (b & LCD_BTN_RIGHT) != 0};
        g_routine_screen.update(g_routine_store, buttons, g_phase.get() != frostbyte::Phase::Autonomous);
        frostbyte::ScreenText text;
        g_routine_screen.render(text);
        for (int i = 0; i < frostbyte::ScreenText::rows; ++i)
            pros::lcd::print(4 + i, "%s", text.line[i]);  // leerer Text loescht eine alte Zeile
        pros::c::task_delay_until(&now_ms, menu_period_ms);
    }
}

}  // namespace

void initialize() {
    pros::lcd::initialize();
    pros::lcd::set_text(1, config::robot_name);
    {
        // Version, Commit, dirty/Datum auf Zeile 0 (Startbildschirm); einmalig, nicht im Steuer-Task.
        char text[frostbyte::BuildInfoText::cols + 1];
        frostbyte::format_build_info(frostbyte::BuildInfo{FB_VERSION, FB_COMMIT, FB_DIRTY != 0, __DATE__}, text,
                                     sizeof text);
        pros::lcd::set_text(0, text);
    }
    if constexpr (config::tuning_enabled && !config::motion_uses_lemlib_pid) {
        frostbyte::TuningSet tuned{config::lateral_pid, config::angular_pid};
        if (frostbyte::load_tuning(g_tuning_store, tuned) == frostbyte::LoadResult::loaded)
            frostbyte::apply_tuning(tuned, g_lat_pid, g_ang_pid);
    }
    g_routine_screen.init(g_routine_store);
    if constexpr (config::link_enabled)
        (void)frostbyte::link_shared();  // Mutex und Endpunkt hier anlegen, nicht erst im Steuer-Task
    if constexpr (config::port_check_enabled || config::link_test_enabled)
        return;  // nur Pruefprogramm (F-03, L-01): kein Steuer-Task, opcontrol() startet es
    // Sensoren der Lokalisierung vor dem Steuer-Task anlegen (D-30); nicht im Pruefprogramm oben.
    g_sensors.create(loc_ports, config::drive_motor, g_loc_devices, g_distance);
    // Antriebsmotoren einzeln ueberwachen (F-19), bevor der Health-Task laeuft.
    if (!g_sensors.register_drive_health(g_health))
        pros::lcd::set_text(1, "FEHLER: Motor ohne Health");
    if (g_sensors.has_imu()) {
        pros::lcd::set_text(2, "IMU kalibriert: nicht bewegen");
        g_sensors.calibrate_imus();
    }
    // Log vor dem Steuer-Task oeffnen (ADR-047); ohne Karte laeuft der Roboter trotzdem, nur ohne Log (Warnung: F-06).
    const bool logging = g_log.open(g_log_sink);
    static pros::Task task(control_task, nullptr, TASK_PRIORITY_MAX - 1, TASK_STACK_DEPTH_DEFAULT, "control");
    if (logging)
        static pros::Task logger(logger_task, nullptr, TASK_PRIORITY_MIN + 1, TASK_STACK_DEPTH_DEFAULT, "logger");
    static pros::Task health(health_task, nullptr, TASK_PRIORITY_DEFAULT, TASK_STACK_DEPTH_DEFAULT, "health");
    static pros::Task display(display_task, nullptr, TASK_PRIORITY_MIN + 1, TASK_STACK_DEPTH_DEFAULT, "display");
    static pros::Task menu(menu_task, nullptr, TASK_PRIORITY_MIN + 1, TASK_STACK_DEPTH_DEFAULT, "menu");
    if constexpr (config::
                      link_enabled)  // Funk zum Partner (L-02): eigener Task, der Steuer-Task fasst pros::Link nie an
        static pros::Task comms(frostbyte::comms_task, nullptr, TASK_PRIORITY_MIN + 1, TASK_STACK_DEPTH_DEFAULT,
                                "comms");
}

void disabled() { g_phase.set(frostbyte::Phase::Disabled); }

void competition_initialize() { g_phase.set(frostbyte::Phase::Disabled); }

void autonomous() { g_phase.set(frostbyte::Phase::Autonomous); }

void opcontrol() {
    if constexpr (config::port_check_enabled)
        frostbyte::port_check_run(config::port_expect, config::port_expect_count);
    if constexpr (config::link_test_enabled)
        frostbyte::link_test_run();  // kehrt nie zurueck
    g_phase.set(frostbyte::Phase::Driver);
    if constexpr (config::port_check_enabled)
        return;  // Pruefprogramm (F-03) verhaelt sich wie vorher: Controller-Anzeige gehoert dem Scan
    // Rückmeldung an den Fahrer (C-04) hier, nicht im Steuer-Task: Controllerbefehle blockieren und sind auf 50 ms getaktet.
    static frostbyte::hal::ProsControllerOutput controller;
    frostbyte::ControllerFeedback feedback(controller, frostbyte::kRunLimitS);
    const std::uint32_t start_ms = pros::millis();
    std::uint32_t now_ms = start_ms;
    while (true) {  // PROS beendet opcontrol(), sobald der Roboter deaktiviert wird
        // Warnung vor dem Robotername (F-06); ein Aufruf je 100 ms genuegt, ControllerFeedback begrenzt die Rate selbst.
        char warn[16];
        g_health.text(g_health_status.load(), warn, sizeof warn);
        feedback.update((now_ms - start_ms) / 1000.0, warn[0] ? warn : config::robot_name);
        pros::c::task_delay_until(&now_ms, feedback_period_ms);
    }
}
