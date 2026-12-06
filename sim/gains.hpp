#pragma once

#include <string>

#include "sim/json.hpp"
#include "sim/route_runner.hpp"

// Reglerwerte zur Laufzeit (SIM-52, ADR-052-Nachtrag): frostbyte_sim --gains <datei.json> ersetzt einzelne Felder der
// Regler aus config/<roboter>.hpp, nur in der Simulation (Gain-Sweep im Prüfstand tools/bench.py). Aufbau:
//   { "stacker": { "lateral": {PidGains-Felder}, "angular": {...}, "motion": {MotionConfig-Felder},
//                  "drive": {"brake_mode": "off|coast|brake|hold"} (D-16) }, "runner": {...} }
// Feldnamen wie in lib/control/pid.hpp bzw. motion_controller.hpp. Schlüssel mit "_" am Anfang sind Kommentare.
// Unbekannter Schlüssel, Nicht-Zahl, negativer oder nicht endlicher Wert: std::runtime_error mit Pfad; dann bleibt
// alles unverändert. Nicht genannte Felder behalten ihren Wert.
namespace frostbyte::sim {

void apply_gains(const Json& gains, RouteControl& stacker, RouteControl& runner);

void apply_gains_file(const std::string& path, RouteControl& stacker, RouteControl& runner);

}  // namespace frostbyte::sim
