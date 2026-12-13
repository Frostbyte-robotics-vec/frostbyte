#pragma once

#include <cstddef>
#include <cstdint>
#include <limits>

#include "control/motion_controller.hpp"
#include "estimation/localization.hpp"
#include "estimation/localization_setup.hpp"
#include "estimation/mcl_localizer.hpp"
#include "match/driver_map.hpp"
#include "match/route_player.hpp"
#include "subsystems/claw.hpp"
#include "subsystems/intake.hpp"
#include "tasks/cycle_controller.hpp"
#include "util/health_monitor.hpp"
#include "util/port_check.hpp"
#include "util/port_table.hpp"
#include "util/rule_guard.hpp"

namespace config::robot_a {
inline constexpr const char* robot_name = "robot_a";
// SIM-55 (Teamentscheidung 13. Dez 2026): beide Roboter sind 15 in; die Regelgrenze SG2 bleibt 24 in (RuleGuard).
inline constexpr double footprint_in = 15.0;
// TODO(HW): Lage der Tracking-Raeder (Versatz vom Drehmittelpunkt, Zoll) fuer FallbackOdometry (estimation/fallback_odometry.hpp, ADR-018):
//   parallel_y_in (Parallelrad, links positiv), perpendicular_x_in (Querrad, vorn positiv). Ebenso Rad-Durchmesser,
//   Ports, Drehrichtung und das IMU-Vorzeichen (Feld: gegen den Uhrzeigersinn positiv).
// GPS-Fusion (ADR-016): Werte und Einbaulage stehen seit D-20 in `localization.gps` (unten), TODO(HW) dort.
// TODO(HW): Ports, Drehrichtungen, Uebersetzungen, Radgroessen folgen mit dem Antriebs-Ticket
// TODO(HW): Rueckfall auf Antriebsencoder (FallbackOdometry, ADR-015/-018): track_width_in und Erkennungsschwellen,
//   sobald die Odometrie verdrahtet wird (Ticket D-13).

// Lokalisierung (D-18, ADR-053): Sensor-Ausstattung und Umrechnung fuer estimation/localization.hpp.
// sensors: umgesetzt sind 2 Tracking-Raeder + 1 oder 2 IMUs (D-19), GPS optional (D-20), bis 4 Distanzsensoren (D-21, unten
// `distance`).
// imu_count = 2 erst, wenn die zweite IMU verbaut ist (Hardware-Entscheidung); dann scale.imu2_sign und Port (D-13) eintragen.
// parallel_count: 1 Parallelrad (2 Tracking-Raeder) oder 2 (3 Tracking-Raeder, D-28). TODO(HW): welcher Roboter 3 Raeder
//   bekommt, entscheidet die Hardware; dann parallel_count = 2, localization.parallel2.y_in, scale.parallel2_sign, Port (D-13).
inline constexpr frostbyte::SensorSuite sensors{
    .imu_count = 1, .has_gps = false, .distance_count = 0, .parallel_count = 1};
static_assert(frostbyte::sensors_supported(sensors),
              "Sensor-Ausstattung nicht umgesetzt (hoechstens 2 IMUs, 4 Distanzsensoren, 2 Parallelraeder)");
// NaN bzw. Vorzeichen 0 = nicht gemessen: Localization ist dann "nicht bereit" und rechnet nicht (geraten wird nichts).
// TODO(HW): Antriebsrad-Durchmesser, Uebersetzung (Radumdrehungen je Motorumdrehung), Vorzeichen von Parallelrad, Querrad
//   und IMU am Roboter bestimmen (D-13/M-14). Schwellen: Startwerte aus den Tests von ADR-015/ADR-018 (Simulation), am
//   Roboter aus Logs nachstellen (D-24).
inline constexpr frostbyte::LocalizationConfig localization{
    .scale = {.tracking_wheel_diameter_in = std::numeric_limits<double>::quiet_NaN(),
              .drive_wheel_diameter_in = std::numeric_limits<double>::quiet_NaN(),
              .drive_wheel_per_motor_rev = std::numeric_limits<double>::quiet_NaN(),
              .parallel_sign = 0,
              .perpendicular_sign = 0,
              .imu_sign = 0},
    .odometry = {.geometry = {.parallel_y_in = std::numeric_limits<double>::quiet_NaN(),
                              .perpendicular_x_in = std::numeric_limits<double>::quiet_NaN()},
                 .drive = {.track_width_in = std::numeric_limits<double>::quiet_NaN(),
                           .jump_deg = 10.0,
                           .still_imu_deg = 0.05,
                           .still_encoder_deg = 0.2,
                           .still_cycles = 20,
                           .suspect_min_cycles = 3},  // D-26, ADR-018-Nachtrag; mit Messwerten aus D-24 prüfen
                 .jump_in = 1.0,
                 .still_wheel_in = 0.01,
                 .still_drive_in = 0.1,
                 .still_cycles = 10},
    // Software-Entscheidung (Startwert): 2 s auf gueltige Rohwerte warten, danach Start auf den Antriebsencodern.
    // TODO(HW): gegen die IMU-Kalibrierzeit am Roboter pruefen (D-13).
    .reset_wait_cycles = 200,
    // GPS (D-20, ADR-016-Nachtrag): an/aus nur ueber sensors.has_gps. Diese Fusionswerte benutzt auch die Simulation (eine Quelle;
    // sim_params.json schaltet dort nur "aktiv"). Startwerte aus SIM-44 (Schaetzung), TODO(HW): aus echten GPS-Logs ableiten (D-24).
    // TODO(HW): Einbaulage des GPS-Sensors messen (Versatz zum Drehmittelpunkt, x vorn / y links; Drehwinkel gegen den
    //   Uhrzeigersinn). NaN = nicht gemessen; mit has_gps = true ist die Lokalisierung dann "nicht bereit".
    .gps = {.enabled = sensors.has_gps,
            .mount = {.x_in = std::numeric_limits<double>::quiet_NaN(),
                      .y_in = std::numeric_limits<double>::quiet_NaN(),
                      .heading_offset_deg = std::numeric_limits<double>::quiet_NaN()},
            .fusion = {.max_error_in = 2.0,
                       .max_speed_in_s = 10.0,
                       .gate_in = 12.0,
                       .position_gain = 0.05,
                       .heading_gain = 0.0,
                       .resync_samples = 25}},
    .cycle_s = 0.010,  // Steuertakt 10 ms (CLAUDE.md, src/main.cpp control_period_ms)
    // Zweites Parallelrad (D-28, ADR-057): an/aus nur ueber sensors.parallel_count. TODO(HW): Lage (y, links positiv) messen.
    .parallel2 = {.enabled = sensors.parallel_count == 2, .y_in = std::numeric_limits<double>::quiet_NaN()},
    // Zweite IMU (D-19, ADR-055): an/aus nur ueber sensors.imu_count. Software-Entscheidung (Startwert): 4 grad Abstand der IMUs,
    // etwa doppelte Drift einer IMU ueber ein Skills-Match (sim_params-Schaetzung 1 grad/min je IMU).
    // TODO(HW): Vorzeichen scale.imu2_sign (0 = nicht gemessen) und Schwelle aus den Logs zweier IMUs (D-24).
    .imu2 = {.enabled = sensors.imu_count == 2, .disagree_deg = 4.0},
};

// Distanzsensoren und Wand-Reset (D-21, ADR-056). sensors.distance_count = 0, bis die Sensoren verbaut sind.
// TODO(HW): Einbaulage je Sensor messen (x vorn / y links vom Drehmittelpunkt, Blickrichtung gegen den Uhrzeigersinn; vorn 0,
//   hinten 180, links 90, rechts -90 grad) und Ports (D-13). NaN = nicht gemessen: wall_reset mit diesem Sensor scheitert.
// Schwellen: Software-Entscheidung (Startwerte). Reichweite 2…78 in (PROS-Distanzsensor bis etwa 2000 mm), Wand hoechstens
// 15 grad schraeg, Korrektur hoechstens 4 in, zweite Wand mindestens 6 in weiter, Konfidenz ab 30 von 63, Median aus 5 Messungen.
// TODO(HW): an der Wand nachmessen (Hardware-Pruefung D-21, Werte nach D-24).
inline constexpr frostbyte::DistanceConfig distance{
    .mount = {{std::numeric_limits<double>::quiet_NaN(), std::numeric_limits<double>::quiet_NaN(), 0.0},
              {std::numeric_limits<double>::quiet_NaN(), std::numeric_limits<double>::quiet_NaN(), 180.0},
              {std::numeric_limits<double>::quiet_NaN(), std::numeric_limits<double>::quiet_NaN(), 90.0},
              {std::numeric_limits<double>::quiet_NaN(), std::numeric_limits<double>::quiet_NaN(), -90.0}},
    .wall = {.min_range_in = 2.0,
             .max_range_in = 78.0,
             .max_angle_deg = 15.0,
             .max_jump_in = 4.0,
             .corner_margin_in = 6.0,
             .min_confidence = 30},
    .samples = 5,
};

// Partikelfilter (MCL, D-22, ADR-058): aus, bis die Distanzsensoren verbaut und gemessen sind (sensors.distance_count > 0).
// Software-Entscheidung (Startwerte, in der Simulation verglichen): Messstreuung 1,5 in (Wolke bei 10 in Startfehler braucht
// ein breites Messmodell), 5 % Ausreisser, Korrektur hoechstens 1 in je Messung. mcl_particles: Partikelzahl (Rechenzeit).
// TODO(HW): Rechenzeit am Brain messen (Hardware-Pruefung D-22); bei Ueberschreitung every_n_cycles erhoehen oder weniger Partikel.
inline constexpr int mcl_particles = 150;
inline constexpr frostbyte::MclConfig mcl{
    .enabled = false,
    .filter = {.sigma_range_in = 1.5,
               .outlier_fraction = 0.05,
               .min_range_in = 2.0,
               .max_range_in = 78.0,
               .min_confidence = 30,
               .occlusion_margin_in = 4.0,
               .motion_xy_per_in = 0.03,
               .motion_xy_floor_in = 0.15,
               .motion_heading_deg = 0.05,
               .resample_n_eff = 0.5},
    .every_n_cycles = 2,
    .init_sigma_xy_in = 6.0,
    .init_sigma_heading_deg = 1.0,
    .gain = 0.5,
    .max_correction_in = 1.0,
};
static_assert(!mcl.enabled || (sensors.distance_count > 0 && frostbyte::mcl_config_valid(mcl)),
              "mcl.enabled braucht verbaute Distanzsensoren und gueltige Werte");

// Fahrer-Belegung (C-03, ADR-014). Grundbelegung identisch auf beiden Robotern; Fahrer bestaetigt sie am Roboter.
inline constexpr frostbyte::Binding bindings[] = {
    {frostbyte::Action::grab, frostbyte::Button::r1},         {frostbyte::Action::place, frostbyte::Button::r2},
    {frostbyte::Action::rotate_cup, frostbyte::Button::l1},   {frostbyte::Action::slow, frostbyte::Button::l2},
    {frostbyte::Action::hold, frostbyte::Button::b},          {frostbyte::Action::toggle_place, frostbyte::Button::a},
    {frostbyte::Action::assist_toggle, frostbyte::Button::x}, {frostbyte::Action::endgame, frostbyte::Button::y},
};
inline constexpr int bindings_count = sizeof(bindings) / sizeof(bindings[0]);

// Fahrerprofile: Tuning-Startwerte, pro Fahrer am Roboter einstellen (TODO(HW)). Profil 0 gilt beim Start.
// Das Team faehrt Tank (D-32): linear wie in der letzten Saison (EZ-Template opcontrol_tank, Stick-Kurve 0).
inline constexpr frostbyte::DriverProfile profiles[] = {
    {"Tank", {.deadband = 0.05, .exponent = 1.0, .max_speed = 1.0}, frostbyte::StickLayout::tank},
    {"Tank vorsichtig", {.deadband = 0.08, .exponent = 3.0, .max_speed = 0.7}, frostbyte::StickLayout::tank},
    {"Arcade", {.deadband = 0.05, .exponent = 2.0, .max_speed = 1.0}, frostbyte::StickLayout::arcade},
};
inline constexpr int profile_count = sizeof(profiles) / sizeof(profiles[0]);
// TODO(HW): Lift (subsystems/lift.hpp, ADR-019): Sensor (Rotation oder Motorencoder), Port, Drehrichtung, Homing-Richtung
//   (home_v-Vorzeichen), die 5 Kalibrierpunkte (Sensorwinkel relativ zu Home -> gemessene Hoehe in Zoll), min_in/max_in,
//   kp, kg, Spannungsgrenzen, Timeouts. Nichts davon raten; Messanleitung in tasks/M-01.md.

// Bewegung (D-05, ADR-017): Startwerte, getunt wird am Testchassis in D-07 (TODO(HW)). Toleranzen und Blocked-Fenster
// sind Software-Entscheidungen; Verstaerkungen und Spurbreite haengen von der Hardware ab.
// TODO(HW): Spurbreite messen (Mitte Rad links bis Mitte Rad rechts); 11.5 ist die Schaetzung aus sim_params.json (SIM-55: Satz des 15-in-Roboters aus CAD-01 fuer beide, vorlaeufig)
inline constexpr frostbyte::MotionConfig motion{
    .max_volts = 12.0,
    .track_width_in = 11.5,
    .turn_tol_deg = 1.5,
    .move_tol_in = 0.5,
    .settle_s = 0.1,
    .near_in = 4.0,
    .near_turn_deg = 20.0,
    .min_move_v = 0.8,  // TODO(HW): Haftreibung kS messen (SIM-48), sim_params.json hat 0.6 V als Schaetzung
    .lookahead_in = 10.0,
    .follow_max_volts = 8.0,
    .blocked_window_s = 0.5,
    .blocked_min_effort_v = 2.0,
    .blocked_min_motion_in = 0.5,
    .blocked_min_motion_deg = 2.0,
    // D-15 Profilmodus (ADR-017 Nachtrag D-15). Standard pid, bis Pruefstand und D-10 am Roboter den Vorteil zeigen.
    .mode = frostbyte::MotionMode::pid,
    // TODO(HW): kS/kV/kA je Rad am Testchassis messen (SIM-08/D-10). Bis dahin die Schaetzungen aus sim_params.json.
    .ff_ks_v = 0.6,
    .ff_kv_v_per_in_s = 0.205,
    .ff_ka_v_per_in_s2 = 0.035,
    // Grenzen so gewaehlt, dass die Vorsteuerung hoechstens max_volts - 2 V braucht (Reserve fuer den PID, Test in
    // test_motion_controller.cpp). D-17: Paare auf dieser Grenze im Pruefstand gesucht (ADR-017 Nachtrag D-17).
    // 11,5 in Spur: 0,6 + 0,205*33,9 + 0,035*70 = 10,0 V; Drehung 0,6 + 0,205*32,1 + 0,035*80,3 = 10,0 V
    // (320 grad/s bzw. 800 grad/s2 mal 0,1004 in/grad Radweg).
    // TODO(HW): nach der kS/kV/kA-Messung neu rechnen; a_max nicht ueber die Haftung der Raeder (Durchdrehen).
    .profile_v_max_in_s = 33.9,
    .profile_a_max_in_s2 = 70.0,
    .profile_turn_v_max_deg_s = 320.0,
    .profile_turn_a_max_deg_s2 = 800.0,
};
// TODO(HW): PID-Verstaerkungen am Roboter tunen (D-07). lateral: V je Zoll, angular: V je Grad.
inline constexpr frostbyte::PidGains lateral_pid{
    .kp = 1.0, .ki = 0.0, .kd = 0.08, .i_zone = 0.0, .i_max_v = 2.0, .out_max_v = 12.0};
inline constexpr frostbyte::PidGains angular_pid{
    .kp = 0.15, .ki = 0.5, .kd = 0.01, .i_zone = 10.0, .i_max_v = 2.0, .out_max_v = 12.0};
// false: eigener Pid (wie in der Simulation). true: lemlib::PID ueber src/lemlib_regulator.hpp, nur zum Vergleich in D-07.
inline constexpr bool motion_uses_lemlib_pid = false;
// D-16: Bremsmodus des Antriebs nach „done“/Timeout/Blocked. off = nur 0 V wie bisher (kein brake()); coast/brake/hold =
// Motor::stop() mit diesem Modus. TODO(HW): Auslaufweg je Modus messen (Hardware-Prüfung D-16), dann wählen.
inline constexpr frostbyte::DriveBrake drive_brake = frostbyte::DriveBrake::off;
// Tuning-Modus (D-06, ADR-020): PID-Werte per Controller aendern und auf der SD-Karte speichern. Nur am Testchassis
// einschalten (Tasten A/B/X und das Steuerkreuz gehoeren dann dem Tuning, nicht dem Fahrer); im Match immer false.
// Gilt nur mit dem eigenen Pid (motion_uses_lemlib_pid = false). Uebernahme ins Repo: Werte hier eintragen (D-07).
inline constexpr bool tuning_enabled = false;

// RuleGuard (M-07, ADR-027). TODO(HW): lift_top_offset_in = Hoehe der hoechsten Roboterstelle ueber dem Boden minus gemessene
// Lifthoehe (bei jeder Lifthoehe konstant, sonst Kurve noetig); Messung in M-09. NaN (Standard) sperrt den Lift
// nach oben immer. Geraten wird nichts.
// TODO(HW) (M-09, ADR-027 Nachtrag): lift_footprint_ceiling_in (Lifthoehe, ab der der Footprint 24" ueberschreitet; +inf wenn nie),
//   arm_min_deg/arm_max_deg (Armbereich mit Footprint <= 24" und Hoehe <= 50", Worst Case ueber die Lifthoehe). NaN (Standard) sperrt
//   Lift nach oben und Arm in beide Richtungen. Messung in M-11.
inline constexpr frostbyte::RuleGuardConfig rule_guard{};

// Health-Monitor (F-06, ADR-048): Schwellen sind Startwerte (Software-Entscheidung), am Roboter pruefen.
// TODO(HW): Drosselschwelle der V5-Motoren (hier 55 C an / 50 C aus) und Akku unter Last (11,0 V an / 11,5 V aus) messen.
inline constexpr frostbyte::HealthConfig health{
    .temp_warn_c = 55.0, .temp_clear_c = 50.0, .battery_warn_v = 11.0, .battery_clear_v = 11.5, .lost_polls = 2};

// Zyklus (C-01, ADR-028). Die Zustands-Timeouts sind Startwerte (Software-Entscheidung), am Roboter pruefen.
// TODO(HW): grip_offset_in = Hoehe des Greifers ueber der gemessenen Lifthoehe (und retreat_lift_in = Lifthoehe beim Rueckzug).
// NaN (Standard) lehnt jeden Zyklus ab bzw. haelt beim Rueckzug die Hoehe. Geraten wird nichts.
inline constexpr frostbyte::CycleConfig cycle{};

// Routen (A-03, ADR-029): Standard-Timeout je Befehlsart, wenn die Route keins nennt. Startwerte (Software-Entscheidung), am
// Roboter und in der Simulation (A-05) pruefen.
inline constexpr frostbyte::RoutePlayerConfig route_player{.goto_s = 8.0,
                                                           .turn_s = 4.0,
                                                           .intake_s = 4.0,
                                                           .cycle_s = 12.0,
                                                           .toggle_s = 4.0,
                                                           .wait_for_s = 10.0,
                                                           .other_s = 1.0,
                                                           .wall_reset_s = 1.0};

// Claw (M-03, ADR-038; ob dieser Roboter einen Greifer hat, ist offen): Startwerte (Software-Entscheidung), am Roboter pruefen.
// TODO(HW): empty_travel_deg (Weg offen -> ganz zu ohne Objekt) und plateau_a je Modus (aus Logs von 50 Griffen) sind absichtlich
// nicht gesetzt (NaN): die Claw bleibt gesperrt (error config), bis sie gemessen sind (M-13). Ebenso Motor-Port, Vorzeichen und die
// Schliess-/Haltespannungen (Objekt nicht zerdruecken, Motor nicht ueberhitzen); die Spannungen und Zeiten hier sind Startwerte.
inline constexpr frostbyte::ClawConfig claw{.open_v = -4.0,
                                            .empty_margin_deg = 5.0,
                                            .grace_s = 0.2,
                                            .stall_deg_s = 10.0,
                                            .plateau_s = 0.1,
                                            .open_settle_s = 0.1,
                                            .open_timeout_s = 1.5,
                                            .close_timeout_s = 1.5,
                                            .cup = {.close_v = 6.0, .hold_v = 2.0},
                                            .pin = {.close_v = 4.0, .hold_v = 1.0}};

// Intake (M-04, ADR-037; ob dieser Roboter einen Intake hat, ist offen): Startwerte (Software-Entscheidung), am Roboter pruefen. Richtung der Rollen legt das Port-Vorzeichen fest.
// TODO(HW): run_v/reverse_v (Rollen duerfen die Einheit nicht zerquetschen), stall_deg_s und jam_s gegen echte Staus messen
// (Logs von Hand ausgeloeste Staus), Bumper-Port und -Polaritaet. Stau-Erkennung nutzt nur die Rollen-Geschwindigkeit.
inline constexpr frostbyte::IntakeConfig intake{.run_v = 10.0,
                                                .reverse_v = -8.0,
                                                .run_timeout_s = 4.0,
                                                .grace_s = 0.3,
                                                .stall_deg_s = 20.0,
                                                .jam_s = 0.25,
                                                .reverse_s = 0.4,
                                                .max_retries = 2,
                                                .bumper_debounce_s = 0.05};

// port_check (F-03): Erwartung je Port (Port mit Vorzeichen, Art, Name, Bewegungstext fuer +Spannung). Leer, bis die
// Ports feststehen (F-07). Mit port_check_enabled = true startet der Roboter nur das Pruefprogramm (src/port_check.hpp); im Match false.
// TODO(HW): Eintraege aus docs/ports.md (F-07) uebernehmen; Ports und Richtungen werden nicht geraten.
// Port-Tabelle (F-07, docs/ports.md). Antrieb und Radio: am 07.12. bestaetigt (F-09); alle anderen sind offen (unassigned_port).
// Negativer Port = Motor umgekehrt (PROS-Konvention). Die Eintraege hier und die Zeilen in docs/ports.md muessen uebereinstimmen (Test).
inline constexpr frostbyte::PortExpect port_expect_table[] = {
    {-1, frostbyte::DeviceKind::motor, "Antrieb L1", "Rad vorwaerts"},   // bestaetigt 07.12. (F-09, Puls)
    {-2, frostbyte::DeviceKind::motor, "Antrieb L2", "Rad vorwaerts"},   // bestaetigt 07.12. (F-09, Puls)
    {-6, frostbyte::DeviceKind::motor, "Antrieb L3", "Rad vorwaerts"},   // bestaetigt 07.12. (F-09, Puls)
    {7, frostbyte::DeviceKind::motor, "Antrieb L4", "Rad vorwaerts"},    // bestaetigt 07.12. (F-09, Puls)
    {11, frostbyte::DeviceKind::motor, "Antrieb R1", "Rad vorwaerts"},   // bestaetigt 07.12. (F-09, Puls)
    {-12, frostbyte::DeviceKind::motor, "Antrieb R2", "Rad vorwaerts"},  // bestaetigt 07.12. (F-09, Puls)
    {13, frostbyte::DeviceKind::motor, "Antrieb R3", "Rad vorwaerts"},   // bestaetigt 07.12. (F-09, Puls)
    {14, frostbyte::DeviceKind::motor, "Antrieb R4", "Rad vorwaerts"},   // bestaetigt 07.12. (F-09, Puls)
    {21, frostbyte::DeviceKind::other, "Radio", nullptr},                // am Port gefunden 07.12. (F-09, Scan)
    {frostbyte::unassigned_port, frostbyte::DeviceKind::rotation, "Track par", nullptr},       // TODO(HW)
    {frostbyte::unassigned_port, frostbyte::DeviceKind::rotation, "Track quer", nullptr},      // TODO(HW)
    {frostbyte::unassigned_port, frostbyte::DeviceKind::imu, "IMU", nullptr},                  // TODO(HW)
    {frostbyte::unassigned_port, frostbyte::DeviceKind::gps, "GPS", nullptr},                  // TODO(HW)
    {frostbyte::unassigned_port, frostbyte::DeviceKind::motor, "Intake", "Rollen einziehen"},  // TODO(HW)
    {frostbyte::unassigned_port, frostbyte::DeviceKind::motor, "Claw", "Claw zu"},             // TODO(HW)
    {frostbyte::unassigned_port, frostbyte::DeviceKind::motor, "Lift", "Lift hoch"},           // TODO(HW)
    {frostbyte::unassigned_port, frostbyte::DeviceKind::rotation, "Lift Sensor", nullptr},     // TODO(HW)
    {frostbyte::unassigned_port, frostbyte::DeviceKind::distance, "Dist vorn", nullptr},       // TODO(HW)
    {frostbyte::unassigned_port, frostbyte::DeviceKind::distance, "Dist hinten", nullptr},     // TODO(HW)
    {frostbyte::unassigned_port, frostbyte::DeviceKind::distance, "Dist links", nullptr},      // TODO(HW)
    {frostbyte::unassigned_port, frostbyte::DeviceKind::distance, "Dist rechts", nullptr},     // TODO(HW)
};
inline constexpr const frostbyte::PortExpect* port_expect = port_expect_table;
inline constexpr int port_expect_count = sizeof(port_expect_table) / sizeof(port_expect_table[0]);
static_assert(frostbyte::port_table_check(port_expect_table, port_expect_count) == frostbyte::PortIssue::ok,
              "Port-Tabelle: doppelter oder ungueltiger Port");
static_assert(frostbyte::distance_ports_match(port_expect_table, port_expect_count, sensors),
              "sensors.distance_count passt nicht zur Zahl der Distanzsensor-Ports (oder 0 = aus)");
static_assert(frostbyte::drive_rows_match(port_expect_table, port_expect_count),
              "Antrieb: ungleich viele Motorzeilen links und rechts, oder zu viele je Seite");

// Antriebsmotoren als Encoder der Lokalisierung (D-30): Getriebeeinsatz (red_100, green_200, blue_600) und Verhalten bei
// stop() (coast, brake, hold). unset = die Motoren werden nicht angelegt, die Lokalisierung rechnet dann nicht.
// Getriebeeinsatz: gruen (Angabe des Teams, 07.12.). Bremsmodus: coast wie letzte Saison (Team, 07.12., D-32/D-33).
// Erst mit beiden Werten legt das Programm die Antriebsmotoren an, der Roboter kann dann fahren.
// TODO(HW): Auslaufen beim Loslassen und Halt nach 0:00 am Roboter pruefen (D-33, M-10).
inline constexpr frostbyte::DriveMotorSetup drive_motor{.gear = frostbyte::MotorGear::green_200,
                                                        .stop = frostbyte::MotorStopMode::coast};
// true: das Brain-Display zeigt in den Zeilen 2/3 den Stand der Lokalisierung (was fehlt bzw. Pose) statt der
// Takt-Statistik (F-04). Zum Einrichten einschalten, im Match false.
inline constexpr bool localization_screen = false;
inline constexpr bool port_check_enabled = false;

// Funk-Link-Test (L-01, ADR-041): Pinger schickt Pings, Reflektor schickt sie zurueck. Mit link_test_enabled = true startet der
// Roboter nur dieses Programm (src/link_test.hpp); im Match false. Zeiten sind Startwerte (Software-Entscheidung).
// TODO(HW): link_port (Funk-Radio, 1..21; 0 = nicht festgelegt), link_id (muss auf beiden Robotern gleich sein) und welche Seite
// Sender und welche Empfaenger ist, am Roboter festlegen; die Rollen werden nicht geraten.
inline constexpr bool link_test_enabled = false;
inline constexpr int link_port = 0;
inline constexpr const char* link_id = "frostbyte";
inline constexpr bool link_is_transmitter = true;
inline constexpr bool link_is_pinger = true;
inline constexpr std::uint32_t link_period_ms = 50;
inline constexpr std::uint32_t link_timeout_ms = 500;

// Funk im Match (L-02, ADR-043): Status, Goal-Stand und Signale (signal/wait_for) zum anderen Roboter, in einem eigenen Task
// (src/link_comms.hpp). Port, Id und Rollen teilt sich der Roboter mit dem Link-Test oben; link_enabled und link_test_enabled
// nie zusammen. Zeiten sind Startwerte (Software-Entscheidung).
// TODO(HW): link_max_packet_bytes ist die Paketobergrenze von pros::Link im Paketmodus; 64 ist eine Annahme, am Gerät messen (L-04).
inline constexpr bool link_enabled = false;
inline constexpr bool link_self_is_robot_a = true;
inline constexpr std::size_t link_max_packet_bytes = 64;
// Selbsttest fuer die Hardware-Pruefung (nur mit link_enabled): der Roboter A sendet alle link_selftest_period_ms das Signal
// link_selftest_name, display_task zeigt den Link-Stand auf den LCD-Zeilen 2/3 (statt der Takt-Statistik). Im Match false.
inline constexpr bool link_selftest = false;
inline constexpr std::uint32_t link_selftest_period_ms = 3000;
inline constexpr const char* link_selftest_name = "ping_test";
inline constexpr std::uint32_t link_task_period_ms = 10;
inline constexpr std::uint32_t link_status_period_ms = 200;
inline constexpr std::uint32_t link_goals_period_ms = 500;
inline constexpr std::uint32_t link_retry_ms = 50;
inline constexpr std::uint32_t link_signal_deadline_ms = 2000;
inline constexpr std::uint32_t link_loss_ms = 1000;

}  // namespace config::robot_a
