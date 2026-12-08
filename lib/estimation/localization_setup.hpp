#pragma once

#include <array>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>

#include "core/logger.hpp"
#include "estimation/localization.hpp"
#include "estimation/mcl_localizer.hpp"
#include "hal/interface/distance.hpp"
#include "hal/interface/motor_group.hpp"
#include "util/port_table.hpp"

// Aufbau der Lokalisierung am Roboter (D-30, ADR-060), ohne PROS und damit auf dem Laptop testbar:
//   localization_ports      welche Geräte aus der Port-Tabelle (config/) angelegt werden dürfen; 0 = nicht anlegen
//   DistanceBank            liest die Distanzsensoren einmal je Takt; Log und Partikelfilter benutzen dieselben Werte
//   step_localization       ein Steuertakt: Localization::update, danach der Partikelfilter
//   LocalizationView & Co.  Stand für die Anzeige am Brain (fehlt etwas? Pose?)
// Die PROS-Geräte selbst legt src/localization_devices.hpp an. Geraten wird nichts: ein offener Port oder ein offener
// Getriebe-/Bremswert lässt das Gerät weg, und Localization rechnet dann nicht.
namespace frostbyte {

enum class MotorGear : unsigned char { unset, red_100, green_200, blue_600 };
enum class MotorStopMode : unsigned char { unset, coast, brake, hold };

// Antriebsmotoren als Encoder: der Getriebeeinsatz skaliert position_deg(), der Bremsmodus gilt für stop() (RuleGuard,
// Matchende). Beides hat absichtlich keinen Standardwert.
struct DriveMotorSetup {
    MotorGear gear = MotorGear::unset;
    MotorStopMode stop = MotorStopMode::unset;
};

constexpr bool drive_motor_set(const DriveMotorSetup& m) {
    return m.gear != MotorGear::unset && m.stop != MotorStopMode::unset;
}

// Namen der Zeilen in der Port-Tabelle (config/ und docs/ports.md).
inline constexpr const char* kDistancePortNames[kDistanceSides] = {"Dist vorn", "Dist hinten", "Dist links",
                                                                   "Dist rechts"};

// Antriebsmotoren (D-31, ADR-061): eine Zeile je Motor, fortlaufend ab 1. Die Anzahl je Seite ist die Zahl der Zeilen in
// config/; die Kapazität ist nur die Speichergröße.
inline constexpr int kMaxDriveMotorsPerSide = hal::MotorGroup::capacity;
inline constexpr const char* kLeftDriveNames[] = {"Antrieb L1", "Antrieb L2", "Antrieb L3", "Antrieb L4",
                                                  "Antrieb L5", "Antrieb L6", "Antrieb L7", "Antrieb L8"};
inline constexpr const char* kRightDriveNames[] = {"Antrieb R1", "Antrieb R2", "Antrieb R3", "Antrieb R4",
                                                   "Antrieb R5", "Antrieb R6", "Antrieb R7", "Antrieb R8"};
inline constexpr int kDriveNames = static_cast<int>(sizeof(kLeftDriveNames) / sizeof(kLeftDriveNames[0]));
static_assert(kMaxDriveMotorsPerSide < kDriveNames, "Namensliste kuerzer als die Kapazitaet");

struct DriveSidePorts {
    int port[kMaxDriveMotorsPerSide]{};  // Vorzeichen je Zeile wie in config/ (negativ = Motor umgekehrt)
    int count = 0;                       // 0 = Seite nicht anlegen
};

struct LocalizationPorts {
    DriveSidePorts left;
    DriveSidePorts right;
    int parallel = 0;
    int perpendicular = 0;
    int imu = 0;
    int gps = 0;
    int parallel2 = 0;
    int imu2 = 0;
    int distance[kDistanceSides]{};
};

constexpr bool same_name(const char* a, const char* b) {
    for (; *a && *a == *b; ++a, ++b) {
    }
    return *a == *b;
}

// Port der Zeile mit diesem Namen und dieser Geräteart; sonst unassigned_port.
constexpr int port_by_name(const PortExpect* table, int count, const char* name, DeviceKind kind) {
    for (int i = 0; i < count; ++i)
        if (table[i].kind == kind && same_name(table[i].name, name))
            return port_valid(table[i].port) ? table[i].port : unassigned_port;
    return unassigned_port;
}

// Höchste Nummer einer vorhandenen Zeile dieser Seite (0 = keine).
constexpr int drive_rows(const PortExpect* table, int count, const char* const* names) {
    int highest = 0;
    for (int n = 0; n < kDriveNames; ++n)
        for (int i = 0; i < count; ++i)
            if (same_name(table[i].name, names[n]))
                highest = n + 1;
    return highest;
}

// Alle Motoren der Seite oder keiner: eine Lücke, ein offener Port oder eine falsche Geräteart lässt die Seite weg.
constexpr DriveSidePorts drive_side_ports(const PortExpect* table, int count, const char* const* names) {
    const int rows = drive_rows(table, count, names);
    DriveSidePorts side;
    if (rows > kMaxDriveMotorsPerSide)
        return side;
    for (int n = 0; n < rows; ++n) {
        side.port[n] = port_by_name(table, count, names[n], DeviceKind::motor);
        if (side.port[n] == unassigned_port)
            return DriveSidePorts{};
    }
    side.count = rows;
    return side;
}

// Für static_assert in config/: gleich viele Zeilen links und rechts, nicht mehr als die Kapazität.
constexpr bool drive_rows_match(const PortExpect* table, int count) {
    const int left = drive_rows(table, count, kLeftDriveNames);
    return left == drive_rows(table, count, kRightDriveNames) && left <= kMaxDriveMotorsPerSide;
}

constexpr LocalizationPorts localization_ports(const PortExpect* table, int count, const SensorSuite& s,
                                               const DriveMotorSetup& motor) {
    auto find = [&](const char* name, DeviceKind kind) { return port_by_name(table, count, name, kind); };
    LocalizationPorts p;
    if (drive_motor_set(motor)) {
        p.left = drive_side_ports(table, count, kLeftDriveNames);
        p.right = drive_side_ports(table, count, kRightDriveNames);
    }
    p.parallel = find("Track par", DeviceKind::rotation);
    p.perpendicular = find("Track quer", DeviceKind::rotation);
    p.imu = find("IMU", DeviceKind::imu);
    if (s.has_gps)
        p.gps = find("GPS", DeviceKind::gps);
    if (s.parallel_count == 2)
        p.parallel2 = find("Track par 2", DeviceKind::rotation);
    if (s.imu_count == 2)
        p.imu2 = find("IMU 2", DeviceKind::imu);
    if (s.distance_count > 0)
        for (int i = 0; i < kDistanceSides; ++i)
            p.distance[i] = find(kDistancePortNames[i], DeviceKind::distance);
    return p;
}

// Erstes Gerät, das für die Odometrie (mit der Ausstattung s) fehlt; nullptr = alles da. Distanzsensoren zählen nicht:
// ohne sie läuft die Odometrie trotzdem.
constexpr const char* localization_missing(const LocalizationPorts& p, const SensorSuite& s,
                                           const DriveMotorSetup& motor) {
    if (!drive_motor_set(motor))
        return "Getriebe/Bremse";
    if (!p.left.count)
        return "Antrieb L";
    if (!p.right.count)
        return "Antrieb R";
    if (!p.parallel)
        return "Track par";
    if (!p.perpendicular)
        return "Track quer";
    if (!p.imu)
        return "IMU";
    if (s.has_gps && !p.gps)
        return "GPS";
    if (s.parallel_count == 2 && !p.parallel2)
        return "Track par 2";
    if (s.imu_count == 2 && !p.imu2)
        return "IMU 2";
    return nullptr;
}

// distance_count = 0 (aus) oder genau die Zahl der Distanzsensor-Zeilen mit Port.
constexpr bool distance_ports_match(const PortExpect* table, int count, const SensorSuite& s) {
    if (s.distance_count == 0)
        return true;
    int n = 0;
    for (const char* name : kDistancePortNames)
        n += port_by_name(table, count, name, DeviceKind::distance) != unassigned_port ? 1 : 0;
    return n == s.distance_count;
}

// Distanzsensoren eines Roboters (Reihenfolge wie DistanceSide); nullptr = nicht verbaut.
class DistanceBank {
public:
    std::array<const hal::DistanceSensor*, kDistanceSides> sensor{};

    // Einmal je Steuertakt.
    void read() {
        for (int i = 0; i < kDistanceSides; ++i)
            readings_[i] = sensor[i] ? sensor[i]->read() : hal::DistanceReading{};
    }
    const MclReadings& readings() const { return readings_; }
    // Spalten d_*_in (Log v2): Werte des letzten read(), ungültig oder nicht verbaut = leer.
    void write(LogRecord& rec) const {
        for (int i = 0; i < kDistanceSides; ++i)
            rec.set_distance(i, readings_[i]);
    }

private:
    MclReadings readings_{};
};

// Ein Steuertakt der Lokalisierung. bank.read() hat der Aufrufer schon gemacht. true: der Partikelfilter hat die Pose
// verschoben. Die Pose steht danach in loc.pose().
template <int N>
bool step_localization(Localization& loc, const LocalizationInputs& in, const DistanceBank& bank, MclLocalizer<N>& mcl,
                       const MclMounts& mounts, double half_field_in) {
    loc.update(in);
    return mcl.step(loc, mounts, half_field_in, [&bank] { return bank.readings(); });
}

enum class LocalizationState : unsigned char { missing_port, missing_values, waiting, running, fallback };

struct LocalizationView {
    LocalizationState state = LocalizationState::missing_port;
    const char* missing = nullptr;  // nur bei missing_port: Name aus localization_missing (statischer Text)
    Pose pose{};
};

// Übergabe an den Anzeige-Task (wie SharedCycleStats): nur der Steuer-Task schreibt. Ganzzahlige Atomics in Tausendsteln;
// die Felder sind einzeln konsistent, nicht als Satz – für eine Anzeige reicht das.
class SharedLocalizationView {
public:
    void publish(LocalizationState state, const char* missing, const Pose& pose) {
        state_.store(state, std::memory_order_relaxed);
        missing_.store(missing, std::memory_order_relaxed);
        x_.store(milli(pose.x_in), std::memory_order_relaxed);
        y_.store(milli(pose.y_in), std::memory_order_relaxed);
        h_.store(milli(pose.heading_deg), std::memory_order_relaxed);
    }
    LocalizationView load() const {
        LocalizationView v;
        v.state = state_.load(std::memory_order_relaxed);
        v.missing = missing_.load(std::memory_order_relaxed);
        v.pose.x_in = x_.load(std::memory_order_relaxed) / 1000.0;
        v.pose.y_in = y_.load(std::memory_order_relaxed) / 1000.0;
        v.pose.heading_deg = h_.load(std::memory_order_relaxed) / 1000.0;
        return v;
    }

private:
    static std::int32_t milli(double v) {
        return std::isfinite(v) && std::fabs(v) < 1e6 ? static_cast<std::int32_t>(std::lround(v * 1000.0)) : 0;
    }
    std::atomic<LocalizationState> state_{LocalizationState::missing_port};
    std::atomic<const char*> missing_{nullptr};
    std::atomic<std::int32_t> x_{0};
    std::atomic<std::int32_t> y_{0};
    std::atomic<std::int32_t> h_{0};
};

// Eine Zeile für das Brain-Display. Nicht im Steuer-Task aufrufen.
inline void localization_status_text(const LocalizationView& v, char* out, std::size_t n) {
    switch (v.state) {
        case LocalizationState::missing_port:
            std::snprintf(out, n, "LOC Port fehlt: %s", v.missing ? v.missing : "?");
            return;
        case LocalizationState::missing_values: std::snprintf(out, n, "LOC Werte in config/ offen"); return;
        case LocalizationState::waiting: std::snprintf(out, n, "LOC wartet auf Sensoren"); return;
        case LocalizationState::running:
        case LocalizationState::fallback:
            std::snprintf(out, n, "x %.1f y %.1f h %.1f%s", v.pose.x_in, v.pose.y_in, v.pose.heading_deg,
                          v.state == LocalizationState::fallback ? " RUECKFALL" : "");
            return;
    }
}

}  // namespace frostbyte
