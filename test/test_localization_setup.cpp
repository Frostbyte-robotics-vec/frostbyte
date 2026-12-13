#include <cmath>
#include <cstring>
#include <string>

#include "config/field_size.hpp"
#include "config/robot_a.hpp"
#include "config/robot_b.hpp"
#include "doctest/doctest.h"
#include "estimation/localization_setup.hpp"
#include "fake_localization_hal.hpp"
#include "sim/json.hpp"
#include "util/port_table.hpp"

// D-30: Geräte aus der Port-Tabelle, ein Lesen der Distanzsensoren je Takt, Partikelfilter im Takt, Statusanzeige.
// Alle Zahlen sind Testwerte, nicht aus config/ oder sim_params.json.
using namespace frostbyte;
using namespace frostbyte::test;

namespace {

const PortExpect kTable[] = {
    {1, DeviceKind::motor, "Antrieb L1", nullptr},
    {-2, DeviceKind::motor, "Antrieb R1", nullptr},
    {3, DeviceKind::rotation, "Track par", nullptr},
    {4, DeviceKind::rotation, "Track quer", nullptr},
    {5, DeviceKind::imu, "IMU", nullptr},
    {6, DeviceKind::gps, "GPS", nullptr},
    {7, DeviceKind::rotation, "Track par 2", nullptr},
    {8, DeviceKind::imu, "IMU 2", nullptr},
    {9, DeviceKind::distance, "Dist vorn", nullptr},
    {10, DeviceKind::distance, "Dist hinten", nullptr},
    {11, DeviceKind::distance, "Dist links", nullptr},
    {12, DeviceKind::distance, "Dist rechts", nullptr},
};
constexpr int kCount = static_cast<int>(sizeof(kTable) / sizeof(kTable[0]));
constexpr DriveMotorSetup kMotor{MotorGear::blue_600, MotorStopMode::coast};
constexpr SensorSuite kAll{.imu_count = 2, .has_gps = true, .distance_count = 4, .parallel_count = 2};
constexpr SensorSuite kBasic{};

int count_assigned(const LocalizationPorts& p) {
    int n = 0;
    for (int d : p.distance)
        n += d != 0 ? 1 : 0;
    return n;
}

}  // namespace

TEST_CASE("localization_ports: volle Ausstattung kommt mit Vorzeichen aus der Tabelle") {
    const LocalizationPorts p = localization_ports(kTable, kCount, kAll, kMotor);
    REQUIRE(p.left.count == 1);
    REQUIRE(p.right.count == 1);
    CHECK(p.left.port[0] == 1);
    CHECK(p.right.port[0] == -2);
    CHECK(p.parallel == 3);
    CHECK(p.perpendicular == 4);
    CHECK(p.imu == 5);
    CHECK(p.gps == 6);
    CHECK(p.parallel2 == 7);
    CHECK(p.imu2 == 8);
    CHECK(p.distance[0] == 9);
    CHECK(p.distance[3] == 12);
    CHECK(localization_missing(p, kAll, kMotor) == nullptr);
}

TEST_CASE("localization_ports: nicht ausgestattete Geräte werden nicht angelegt") {
    const LocalizationPorts p = localization_ports(kTable, kCount, kBasic, kMotor);
    CHECK(p.gps == 0);
    CHECK(p.imu2 == 0);
    CHECK(p.parallel2 == 0);
    CHECK(count_assigned(p) == 0);  // distance_count = 0
    CHECK(localization_missing(p, kBasic, kMotor) == nullptr);
}

TEST_CASE("localization_ports: ohne Getriebe oder Bremsmodus keine Antriebsmotoren") {
    for (const DriveMotorSetup m : {DriveMotorSetup{}, DriveMotorSetup{MotorGear::blue_600, MotorStopMode::unset},
                                    DriveMotorSetup{MotorGear::unset, MotorStopMode::coast}}) {
        const LocalizationPorts p = localization_ports(kTable, kCount, kBasic, m);
        CHECK(p.left.count == 0);
        CHECK(p.right.count == 0);
        REQUIRE(localization_missing(p, kBasic, m) != nullptr);
        CHECK(std::string(localization_missing(p, kBasic, m)) == "Getriebe/Bremse");
    }
}

TEST_CASE("localization_ports: offener Port, falsche Art und fehlende Zeile zählen als nicht angelegt") {
    const PortExpect t[] = {{1, DeviceKind::motor, "Antrieb L1", nullptr},
                            {2, DeviceKind::motor, "Antrieb R1", nullptr},
                            {unassigned_port, DeviceKind::rotation, "Track par", nullptr},
                            {4, DeviceKind::gps, "Track quer", nullptr}};
    const LocalizationPorts p = localization_ports(t, 4, kBasic, kMotor);
    CHECK(p.parallel == 0);
    CHECK(p.perpendicular == 0);
    CHECK(p.imu == 0);
    CHECK(std::string(localization_missing(p, kBasic, kMotor)) == "Track par");
}

TEST_CASE("D-31: vier Zeilen je Seite liefern vier Ports mit Vorzeichen") {
    const PortExpect t[] = {
        {-1, DeviceKind::motor, "Antrieb L1", nullptr}, {-2, DeviceKind::motor, "Antrieb L2", nullptr},
        {-6, DeviceKind::motor, "Antrieb L3", nullptr}, {7, DeviceKind::motor, "Antrieb L4", nullptr},
        {11, DeviceKind::motor, "Antrieb R1", nullptr}, {-12, DeviceKind::motor, "Antrieb R2", nullptr},
        {13, DeviceKind::motor, "Antrieb R3", nullptr}, {14, DeviceKind::motor, "Antrieb R4", nullptr},
    };
    const LocalizationPorts p = localization_ports(t, 8, kBasic, kMotor);
    REQUIRE(p.left.count == 4);
    REQUIRE(p.right.count == 4);
    const int left[4] = {-1, -2, -6, 7};
    const int right[4] = {11, -12, 13, 14};
    for (int i = 0; i < 4; ++i) {
        CHECK(p.left.port[i] == left[i]);
        CHECK(p.right.port[i] == right[i]);
    }
    CHECK(drive_rows_match(t, 8));
}

TEST_CASE("D-31: Lücke, offener Port oder falsche Art: die Seite wird gar nicht angelegt") {
    const PortExpect gap[] = {{1, DeviceKind::motor, "Antrieb L1", nullptr},
                              {2, DeviceKind::motor, "Antrieb L3", nullptr},
                              {3, DeviceKind::motor, "Antrieb R1", nullptr}};
    const PortExpect open[] = {{1, DeviceKind::motor, "Antrieb L1", nullptr},
                               {unassigned_port, DeviceKind::motor, "Antrieb L2", nullptr},
                               {3, DeviceKind::motor, "Antrieb R1", nullptr}};
    const PortExpect kind[] = {{1, DeviceKind::motor, "Antrieb L1", nullptr},
                               {2, DeviceKind::rotation, "Antrieb L2", nullptr},
                               {3, DeviceKind::motor, "Antrieb R1", nullptr}};
    for (const PortExpect* t : {gap, open, kind}) {
        const LocalizationPorts p = localization_ports(t, 3, kBasic, kMotor);
        CHECK(p.left.count == 0);
        CHECK(p.right.count == 1);
        REQUIRE(localization_missing(p, kBasic, kMotor) != nullptr);
        CHECK(std::string(localization_missing(p, kBasic, kMotor)) == "Antrieb L");
    }
}

TEST_CASE("D-31: drive_rows_match verlangt gleich viele Zeilen je Seite und höchstens die Kapazität") {
    const PortExpect uneven[] = {{1, DeviceKind::motor, "Antrieb L1", nullptr},
                                 {2, DeviceKind::motor, "Antrieb L2", nullptr},
                                 {3, DeviceKind::motor, "Antrieb R1", nullptr}};
    CHECK_FALSE(drive_rows_match(uneven, 3));
    const PortExpect too_many[] = {{1, DeviceKind::motor, "Antrieb L7", nullptr}};
    CHECK_FALSE(drive_rows_match(too_many, 1));
    CHECK(drive_rows_match(kTable, kCount));
    CHECK(drive_rows_match(config::robot_a::port_expect, config::robot_a::port_expect_count));
    CHECK(drive_rows_match(config::robot_b::port_expect, config::robot_b::port_expect_count));
}

TEST_CASE("config: distance_count passt zur Zahl der Distanzsensor-Ports (oder ist 0)") {
    CHECK(distance_ports_match(config::robot_a::port_expect, config::robot_a::port_expect_count,
                               config::robot_a::sensors));
    CHECK(distance_ports_match(config::robot_b::port_expect, config::robot_b::port_expect_count,
                               config::robot_b::sensors));
    const SensorSuite four{.distance_count = 4};
    const SensorSuite three{.distance_count = 3};
    CHECK(distance_ports_match(kTable, kCount, four));
    CHECK_FALSE(distance_ports_match(kTable, kCount, three));
}

TEST_CASE("DistanceBank: liest jeden Sensor einmal und schreibt dieselben Werte ins Log") {
    struct Counting : hal::DistanceSensor {
        mutable int reads = 0;
        hal::DistanceReading read() const override {
            ++reads;
            hal::DistanceReading r;
            r.valid = true;
            r.distance_in = 10.0 + reads;
            return r;
        }
        bool connected() const override { return true; }
    } front, right;
    DistanceBank bank;
    bank.sensor[0] = &front;
    bank.sensor[3] = &right;
    bank.read();
    CHECK(front.reads == 1);
    CHECK(right.reads == 1);
    LogRecord rec;
    bank.write(rec);
    bank.write(rec);
    CHECK(front.reads == 1);  // Log liest nicht erneut
    CHECK(rec.d_front_in == doctest::Approx(11.0));
    CHECK(rec.d_right_in == doctest::Approx(11.0));
    CHECK_FALSE(std::isfinite(rec.d_back_in));
    CHECK_FALSE(bank.readings()[1].valid);
}

TEST_CASE("step_localization: Partikelfilter korrigiert x/y aus der Bank; ausgeschaltet ändert er nichts") {
    LocalizationConfig c;
    c.scale = SensorScale{.tracking_wheel_diameter_in = 2.0,
                          .drive_wheel_diameter_in = 3.0,
                          .drive_wheel_per_motor_rev = 0.5,
                          .parallel_sign = 1,
                          .perpendicular_sign = 1,
                          .imu_sign = 1};
    c.odometry.geometry = TrackingGeometry{2.5, -3.0};
    c.odometry.drive = DriveOdometryParams{12.0, 3.0, 0.05, 0.2, 20};
    c.odometry.jump_in = 1.0;
    c.odometry.still_wheel_in = 0.01;
    c.odometry.still_drive_in = 0.1;
    c.odometry.still_cycles = 100000;
    c.reset_wait_cycles = 5;
    c.cycle_s = 0.01;

    MclConfig m;
    m.filter = {.sigma_range_in = 1.5,
                .outlier_fraction = 0.05,
                .min_range_in = 1.0,
                .max_range_in = 120.0,
                .min_confidence = 20,
                .occlusion_margin_in = 4.0,
                .motion_xy_per_in = 0.03,
                .motion_xy_floor_in = 0.15,
                .motion_heading_deg = 0.05,
                .resample_n_eff = 0.5};
    m.every_n_cycles = 2;
    m.init_sigma_xy_in = 6.0;
    m.init_sigma_heading_deg = 1.0;
    m.gain = 1.0;
    m.max_correction_in = 2.0;

    // Roboter steht in Wahrheit bei (4, 0), die Lokalisierung startet bei (0, 0). Feld halb 50 in, Sensoren in der Mitte.
    MclMounts mounts{};
    mounts[0] = {0.0, 0.0, 0.0};
    mounts[1] = {0.0, 0.0, 180.0};
    mounts[2] = {0.0, 0.0, 90.0};
    mounts[3] = {0.0, 0.0, -90.0};
    FakeDistance d[4];
    const double dist_in[4] = {46.0, 54.0, 50.0, 50.0};
    DistanceBank bank;
    for (int i = 0; i < 4; ++i) {
        d[i].reading = {.valid = true, .distance_in = dist_in[i], .confidence = 60};
        bank.sensor[i] = &d[i];
    }

    for (const bool enabled : {false, true}) {
        CAPTURE(enabled);
        m.enabled = enabled;
        Localization loc(c);
        MclLocalizer<150> mcl(m, 7);
        loc.request_reset(Pose{});
        const LocalizationInputs still{};
        for (int k = 0; k < 200; ++k) {
            bank.read();
            step_localization(loc, still, bank, mcl, mounts, 50.0);
        }
        REQUIRE(loc.started());
        if (enabled)
            CHECK(loc.pose().x_in == doctest::Approx(4.0).epsilon(0.25));
        else
            CHECK(loc.pose().x_in == 0.0);
    }
}

TEST_CASE("localization_status_text: fehlender Port, offene Werte, wartet, läuft") {
    char t[40];
    localization_status_text(LocalizationView{LocalizationState::missing_port, "IMU", {}}, t, sizeof t);
    CHECK(std::string(t) == "LOC Port fehlt: IMU");
    localization_status_text(LocalizationView{LocalizationState::missing_values, nullptr, {}}, t, sizeof t);
    CHECK(std::string(t) == "LOC Werte in config/ offen");
    localization_status_text(LocalizationView{LocalizationState::waiting, nullptr, {}}, t, sizeof t);
    CHECK(std::string(t) == "LOC wartet auf Sensoren");
    localization_status_text(LocalizationView{LocalizationState::running, nullptr, Pose{12.34, -5.0, 90.0}}, t,
                             sizeof t);
    CHECK(std::string(t) == "x 12.3 y -5.0 h 90.0");
    localization_status_text(LocalizationView{LocalizationState::fallback, nullptr, Pose{1.0, 2.0, 3.0}}, t, sizeof t);
    CHECK(std::string(t) == "x 1.0 y 2.0 h 3.0 RUECKFALL");
}

TEST_CASE("SharedLocalizationView: gibt Zustand, fehlendes Gerät und Pose weiter") {
    SharedLocalizationView s;
    s.publish(LocalizationState::running, nullptr, Pose{3.5, -2.25, 179.5});
    const LocalizationView v = s.load();
    CHECK(v.state == LocalizationState::running);
    CHECK(v.pose.x_in == doctest::Approx(3.5));
    CHECK(v.pose.y_in == doctest::Approx(-2.25));
    CHECK(v.pose.heading_deg == doctest::Approx(179.5));
}

TEST_CASE("config/field_size.hpp entspricht feld_in aus field/field.json") {
    const auto f = frostbyte::sim::load_json_file(std::string(FB_ROOT_DIR) + "/field/field.json");
    CHECK(config::field_in == doctest::Approx(f.at("feld_in").as_number()));
}
