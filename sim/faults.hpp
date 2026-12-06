#pragma once

#include <cstdint>
#include <string>

#include "sim/json.hpp"

// Fehlerquellen im Fahrmodell (SIM-50, ADR-008-Nachtrag): roboter.<name>.fehlerquellen in sim_params.json.
// Fehlt der Block oder ist "aktiv": false, sind alle Werte 0 = aus (Logs byte-gleich wie ohne den Block).
// tools/bench.py --fehler schaltet ihn für einen Prüfstandslauf ein.
namespace frostbyte::sim {

struct FaultParams {
    int totzeit_ms = 0;                  // Steuertakt -> wirksame Spannung; Vielfaches von schritt_ms
    double asymmetrie = 0.0;             // Betrag; je Lauf gezogen in [-a, a]: links (1 + x), rechts (1 - x)
    double encoder_aufloesung_in = 0.0;  // Weg je Tick am Tracking-Rad/Encoder; 0 = stufenlos
    double imu_aufloesung_deg = 0.0;     // Stufe der IMU-Richtung; 0 = stufenlos
    double akku_einbruch_V_pro_V = 0.0;  // SIM-53: Einbruch je V Momentanspannung (Summe beider Seiten); 0 = aus
    double dreh_reibung_V = 0.0;         // SIM-53: Zusatz-Haftreibung je Seite bei Punktdrehung; 0 = aus
};

// Wirft std::runtime_error bei fehlenden Werten (nur wenn aktiv), negativen Werten, asymmetrie >= 0,5 oder einer
// Totzeit, die kein Vielfaches von schritt_ms ist.
FaultParams load_fault_params(const Json& params, const std::string& robot, int schritt_ms);

// Asymmetrie dieses Laufs: gleichverteilt in [-max, max], eigener Zufallsstrom aus dem Seed (Kennzahl 4).
double draw_asymmetry(double max_fraction, std::uint64_t seed);

}  // namespace frostbyte::sim
