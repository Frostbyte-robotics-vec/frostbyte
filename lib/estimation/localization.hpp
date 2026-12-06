#pragma once

#include <cmath>

#include "core/logger.hpp"
#include "core/units.hpp"
#include "estimation/fallback_odometry.hpp"
#include "estimation/pose.hpp"
#include "hal/interface/imu.hpp"
#include "hal/interface/motor.hpp"
#include "hal/interface/rotation_sensor.hpp"

// Lokalisierung (D-18, ADR-053): liefert einmal je Steuertakt die Pose, die der Roboter benutzt. Heute steckt dahinter die
// FallbackOdometry (2 Tracking-Räder + IMU, Rückfall auf die Antriebsencoder, ADR-018); D-19 (zweite IMU), D-20 (GPS) und
// D-21/D-22 (Distanzsensoren) hängen sich hier ein. Drei Teile:
//   LocalizationInputs        Rohwerte eines Takts in Zoll/Grad mit Gültigkeit (reine Daten, testbar ohne Geräte)
//   read_localization_inputs  liest die HAL-Geräte und rechnet um (Raddurchmesser, Übersetzung, Vorzeichen aus config/)
//   Localization              besitzt die Odometrie; meldet den Übergang in den Rückfall als Log-Token
// Kein new, keine Ausgabe: läuft im Steuer-Task. Nicht endliche Werte in config/ (TODO(HW)) machen sie "nicht bereit":
// dann wird nicht gerechnet, statt mit geratenen Werten eine falsche Pose zu liefern.
namespace frostbyte {

// Sensor-Ausstattung je Roboter (config/). Umgesetzt sind heute 1 IMU, kein GPS, keine Distanzsensoren; mehr lehnt
// sensors_supported() ab, bis D-19 (zweite IMU), D-20 (GPS) und D-21 (Distanzsensoren) es einbauen.
struct SensorSuite {
    int imu_count = 1;
    bool has_gps = false;
    int distance_count = 0;
};

constexpr bool sensors_supported(const SensorSuite& s) {
    return s.imu_count == 1 && !s.has_gps && s.distance_count == 0;
}

struct LocalizationInputs {
    double left_in = 0.0;   // Wegsumme linke Antriebsseite
    double right_in = 0.0;  // Wegsumme rechte Antriebsseite
    bool drive_valid = true;
    double parallel_in = 0.0;  // Wegsumme Parallelrad (rollt in x-Richtung des Roboters)
    bool parallel_valid = true;
    double perpendicular_in = 0.0;  // Wegsumme Querrad (rollt in y-Richtung)
    bool perpendicular_valid = true;
    double imu_heading_deg = 0.0;  // schon im Feldsinn (gegen den Uhrzeigersinn positiv)
    bool imu_valid = true;
};

// Umrechnung der Gerätewerte. Alle Werte am Roboter einzumessen (TODO(HW) in config/).
struct SensorScale {
    double tracking_wheel_diameter_in = 0.0;
    double drive_wheel_diameter_in = 0.0;
    double drive_wheel_per_motor_rev = 0.0;  // Radumdrehungen je Umdrehung am Motorausgang (Übersetzung)
    int parallel_sign = 1;                   // +1/-1: Drehrichtung des Sensors gegenüber "Roboter fährt vorwärts"
    int perpendicular_sign = 1;              // +1/-1: gegenüber "Roboter fährt nach links"
    int imu_sign = 1;                        // +1/-1: gegenüber "gegen den Uhrzeigersinn positiv"
};

struct LocalizationConfig {
    SensorScale scale;
    FallbackOdometryParams odometry;
    // Timeout des Reset-Wunschs in Steuertakten: so lange wird auf gültige Rohwerte aller Quellen gewartet (z. B. IMU-
    // Kalibrierung); danach genügen gültige Antriebsencoder, die übrigen Quellen gelten als ausgefallen (Rückfall).
    int reset_wait_cycles = 0;
};

// Geräte der Lokalisierung; nullptr = noch nicht angelegt (Port offen). Antrieb: je Seite ein Motor als Encoder.
struct LocalizationDevices {
    const hal::Motor* left = nullptr;
    const hal::Motor* right = nullptr;
    const hal::RotationSensor* parallel = nullptr;
    const hal::RotationSensor* perpendicular = nullptr;
    const hal::Imu* imu = nullptr;

    bool complete() const { return left && right && parallel && perpendicular && imu; }
};

inline LocalizationInputs read_localization_inputs(const LocalizationDevices& d, const SensorScale& s) {
    const double track_in_per_deg = pi * s.tracking_wheel_diameter_in / 360.0;
    const double drive_in_per_deg = pi * s.drive_wheel_diameter_in * s.drive_wheel_per_motor_rev / 360.0;
    LocalizationInputs in;
    in.drive_valid = d.left && d.right && d.left->connected() && d.right->connected();
    if (in.drive_valid) {
        in.left_in = d.left->position_deg() * drive_in_per_deg;
        in.right_in = d.right->position_deg() * drive_in_per_deg;
    }
    in.parallel_valid = d.parallel && d.parallel->connected();
    if (in.parallel_valid)
        in.parallel_in = s.parallel_sign * d.parallel->position_deg() * track_in_per_deg;
    in.perpendicular_valid = d.perpendicular && d.perpendicular->connected();
    if (in.perpendicular_valid)
        in.perpendicular_in = s.perpendicular_sign * d.perpendicular->position_deg() * track_in_per_deg;
    in.imu_valid = d.imu && d.imu->connected() && !d.imu->calibrating();
    if (in.imu_valid)
        in.imu_heading_deg = s.imu_sign * d.imu->heading_deg();
    return in;
}

// Token der Spalte `event` (docs/log_format.md) für den Übergang in den Rückfall; none -> nullptr.
inline const char* fallback_token(TrackedFallbackReason r) {
    switch (r) {
        case TrackedFallbackReason::none: return nullptr;
        case TrackedFallbackReason::parallel_invalid: return "ODO:FALLBACK:PARALLEL_INVALID";
        case TrackedFallbackReason::parallel_jump: return "ODO:FALLBACK:PARALLEL_JUMP";
        case TrackedFallbackReason::parallel_stall: return "ODO:FALLBACK:PARALLEL_STALL";
        case TrackedFallbackReason::perpendicular_invalid: return "ODO:FALLBACK:PERPENDICULAR_INVALID";
        case TrackedFallbackReason::perpendicular_jump: return "ODO:FALLBACK:PERPENDICULAR_JUMP";
        case TrackedFallbackReason::perpendicular_stall: return "ODO:FALLBACK:PERPENDICULAR_STALL";
        case TrackedFallbackReason::imu: return "ODO:FALLBACK:IMU";
    }
    return nullptr;
}

class Localization {
public:
    explicit Localization(const LocalizationConfig& c)
        : ready_(valid(c)), wait_cycles_(c.reset_wait_cycles), odo_(c.odometry) {}

    // Alle Werte aus config/ endlich und sinnvoll? Sonst bleiben reset() und update() ohne Wirkung.
    bool ready() const { return ready_; }
    // Ein Reset ist gelungen; erst danach ist pose() eine Schätzung für diesen Lauf.
    bool started() const { return started_; }
    bool reset_pending() const { return reset_pending_; }

    // Neuer Lauf bzw. bekannte Pose: setzt Pose und Bezugswerte, hebt einen Rückfall und ein offenes Token auf. Nur mit
    // gültigen, endlichen Rohwerten aller Quellen (sonst wäre der nächste echte Wert ein Sprung und damit ein Rückfall für
    // den ganzen Lauf, z. B. wenn das IMU beim Start noch kalibriert). false = nichts geändert.
    bool reset(const Pose& pose, const LocalizationInputs& in) {
        if (!ready_ || !all_valid(in))
            return false;
        last_left_in_ = in.left_in;
        last_right_in_ = in.right_in;
        odo_.reset(pose, in.left_in, in.right_in, in.parallel_in, in.perpendicular_in, in.imu_heading_deg);
        started_ = true;
        reset_pending_ = false;
        event_ = nullptr;
        return true;
    }

    // Beginn eines Laufs (Steuer-Task, ADR-053): die alte Pose gilt nicht mehr; update() setzt im ersten Takt mit gültigen
    // Rohwerten zurück, nach reset_wait_cycles Takten auch nur mit gültigen Antriebsencodern (dann sofort Rückfall mit
    // Token). Ein offenes Token des alten Laufs entfällt (es gehört nicht in die neue Log-Datei).
    void request_reset(const Pose& pose) {
        if (!ready_)
            return;
        reset_pose_ = pose;
        reset_pending_ = true;
        reset_waited_ = 0;
        started_ = false;
        event_ = nullptr;
    }

    // Einmal je Steuertakt. Mit offenem Reset-Wunsch: Reset versuchen, sonst nichts. Danach fortschreiben; ungültige
    // Antriebsencoder halten den letzten Wert (keine NaN in der Odometrie), Tracking-Räder und IMU prüft die
    // FallbackOdometry selbst.
    void update(const LocalizationInputs& in) {
        if (reset_pending_) {
            if (!reset(reset_pose_, in) && ++reset_waited_ >= wait_cycles_)
                start_degraded(in);
            return;
        }
        if (!started_)
            return;
        last_left_in_ = finite_or(in.left_in, last_left_in_, in.drive_valid);
        last_right_in_ = finite_or(in.right_in, last_right_in_, in.drive_valid);
        const bool was_degraded = odo_.degraded();
        odo_.update(last_left_in_, last_right_in_, in.parallel_in, in.parallel_valid, in.perpendicular_in,
                    in.perpendicular_valid, in.imu_heading_deg, in.imu_valid && std::isfinite(in.imu_heading_deg));
        if (!was_degraded && odo_.degraded())
            event_ = fallback_token(odo_.fallback_reason());
    }

    const Pose& pose() const { return odo_.pose(); }
    bool degraded() const { return odo_.degraded(); }
    TrackedFallbackReason fallback_reason() const { return odo_.fallback_reason(); }

    // Token für das Log, bis clear_event() bestätigt, dass es aufgezeichnet ist (nicht jeder Takt ist ein Logtakt, und
    // record() kann scheitern). nullptr = nichts offen.
    const char* pending_event() const { return event_; }
    void clear_event() { event_ = nullptr; }

private:
    // Wartezeit abgelaufen: Start auf den Antriebsencodern. Ungültige Quellen bekommen einen neutralen Bezugswert; das
    // folgende update() mit denselben Rohwerten sieht ihre Flags und schaltet die FallbackOdometry in den Rückfall.
    void start_degraded(const LocalizationInputs& in) {
        if (!in.drive_valid || !std::isfinite(in.left_in) || !std::isfinite(in.right_in))
            return;  // ohne Encoder gibt es keinen Rückfall darunter: weiter warten
        const bool par_ok = in.parallel_valid && std::isfinite(in.parallel_in);
        const bool perp_ok = in.perpendicular_valid && std::isfinite(in.perpendicular_in);
        const bool imu_ok = in.imu_valid && std::isfinite(in.imu_heading_deg);
        last_left_in_ = in.left_in;
        last_right_in_ = in.right_in;
        odo_.reset(reset_pose_, in.left_in, in.right_in, par_ok ? in.parallel_in : 0.0,
                   perp_ok ? in.perpendicular_in : 0.0, imu_ok ? in.imu_heading_deg : 0.0);
        started_ = true;
        reset_pending_ = false;
        event_ = nullptr;
        LocalizationInputs same = in;
        same.parallel_valid = par_ok;
        same.perpendicular_valid = perp_ok;
        same.imu_valid = imu_ok;
        update(same);
    }

    static bool all_valid(const LocalizationInputs& in) {
        return in.drive_valid && in.parallel_valid && in.perpendicular_valid && in.imu_valid &&
               std::isfinite(in.left_in) && std::isfinite(in.right_in) && std::isfinite(in.parallel_in) &&
               std::isfinite(in.perpendicular_in) && std::isfinite(in.imu_heading_deg);
    }
    static double finite_or(double v, double fallback, bool valid) { return valid && std::isfinite(v) ? v : fallback; }
    static bool pos(double v) { return std::isfinite(v) && v > 0.0; }
    static bool sign(int s) { return s == 1 || s == -1; }
    static bool valid(const LocalizationConfig& c) {
        const SensorScale& s = c.scale;
        const FallbackOdometryParams& o = c.odometry;
        return pos(s.tracking_wheel_diameter_in) && pos(s.drive_wheel_diameter_in) &&
               pos(s.drive_wheel_per_motor_rev) && sign(s.parallel_sign) && sign(s.perpendicular_sign) &&
               sign(s.imu_sign) && std::isfinite(o.geometry.parallel_y_in) &&
               std::isfinite(o.geometry.perpendicular_x_in) && pos(o.drive.track_width_in) && pos(o.drive.jump_deg) &&
               pos(o.drive.still_imu_deg) && pos(o.drive.still_encoder_deg) && o.drive.still_cycles > 0 &&
               pos(o.jump_in) && pos(o.still_wheel_in) && pos(o.still_drive_in) && o.still_cycles > 0 &&
               c.reset_wait_cycles > 0;
    }

    bool ready_;
    int wait_cycles_;
    bool started_ = false;
    bool reset_pending_ = false;
    int reset_waited_ = 0;
    Pose reset_pose_;
    FallbackOdometry odo_;
    double last_left_in_ = 0.0;
    double last_right_in_ = 0.0;
    const char* event_ = nullptr;
};

// Logzeile des Steuer-Tasks (D-18): Pose (falls gestartet) eintragen, offenes Rückfall-Token anhängen, aufzeichnen. Das
// Token wird nur gelöscht, wenn die Zeile wirklich angenommen wurde; sonst steht es in der nächsten Logzeile.
// Log: alles mit bool record(const LogRecord&), z. B. Logger<N>.
template <typename Log>
bool record_with_localization(Log& log, LogRecord& rec, Localization& loc) {
    if (loc.started()) {
        rec.x_in = loc.pose().x_in;
        rec.y_in = loc.pose().y_in;
        rec.h_deg = loc.pose().heading_deg;
    }
    const char* token = loc.pending_event();
    LogRecord::append_event(rec.event, token);
    const bool ok = log.record(rec);
    if (ok && token)
        loc.clear_event();
    return ok;
}

}  // namespace frostbyte
