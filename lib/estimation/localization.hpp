#pragma once

#include <cmath>

#include "core/logger.hpp"
#include "core/units.hpp"
#include "estimation/fallback_odometry.hpp"
#include "estimation/gps_fusion.hpp"
#include "estimation/gps_mount.hpp"
#include "estimation/imu_pair.hpp"
#include "estimation/parallel_pair.hpp"
#include "estimation/pose.hpp"
#include "estimation/wall_reset.hpp"
#include "hal/interface/gps.hpp"
#include "hal/interface/imu.hpp"
#include "hal/interface/motor.hpp"
#include "hal/interface/rotation_sensor.hpp"

// Lokalisierung (D-18, ADR-053): liefert einmal je Steuertakt die Pose, die der Roboter benutzt. Heute steckt dahinter die
// FallbackOdometry (2 Tracking-Räder + IMU, Rückfall auf die Antriebsencoder, ADR-018), davor optional ImuPair (zweite IMU,
// D-19, ADR-055) und ParallelPair (zweites Parallelrad, D-28, ADR-057), dazu GPS (D-20); D-21/D-22 (Distanzsensoren) hängen
// sich hier ein. Drei Teile:
//   LocalizationInputs        Rohwerte eines Takts in Zoll/Grad mit Gültigkeit (reine Daten, testbar ohne Geräte)
//   read_localization_inputs  liest die HAL-Geräte und rechnet um (Raddurchmesser, Übersetzung, Vorzeichen aus config/)
//   Localization              besitzt die Odometrie; meldet den Übergang in den Rückfall als Log-Token
// Kein new, keine Ausgabe: läuft im Steuer-Task. Nicht endliche Werte in config/ (TODO(HW)) machen sie "nicht bereit":
// dann wird nicht gerechnet, statt mit geratenen Werten eine falsche Pose zu liefern.
namespace frostbyte {

// Sensor-Ausstattung je Roboter (config/). Umgesetzt sind 1 oder 2 IMUs (D-19), GPS optional (D-20), bis 4 Distanzsensoren für
// den Wand-Reset (D-21, config distance); mehr lehnt sensors_supported() ab.
struct SensorSuite {
    int imu_count = 1;
    bool has_gps = false;
    int distance_count = 0;
    int parallel_count = 1;  // Parallelräder: 1, oder 2 (dann 3 Tracking-Räder mit dem Querrad, D-28)
};

constexpr bool sensors_supported(const SensorSuite& s) {
    return (s.imu_count == 1 || s.imu_count == 2) && s.distance_count >= 0 && s.distance_count <= 4 &&
           (s.parallel_count == 1 || s.parallel_count == 2);
}

struct LocalizationInputs {
    double left_in = 0.0;   // Wegsumme linke Antriebsseite
    double right_in = 0.0;  // Wegsumme rechte Antriebsseite
    bool drive_valid = true;
    double parallel_in = 0.0;  // Wegsumme Parallelrad (rollt in x-Richtung des Roboters)
    bool parallel_valid = true;
    double parallel2_in = 0.0;  // Wegsumme zweites Parallelrad (nur mit parallel_count = 2)
    bool parallel2_valid = true;
    double perpendicular_in = 0.0;  // Wegsumme Querrad (rollt in y-Richtung)
    bool perpendicular_valid = true;
    double imu_heading_deg = 0.0;  // schon im Feldsinn (gegen den Uhrzeigersinn positiv)
    bool imu_valid = true;
    double imu2_heading_deg = 0.0;  // zweite IMU (nur mit imu_count = 2), schon im Feldsinn
    bool imu2_valid = true;
    GpsReading gps{};  // Pose des Drehmittelpunkts (Einbaulage schon herausgerechnet); valid = false: keine Messung
};

// Umrechnung der Gerätewerte. Alle Werte am Roboter einzumessen (TODO(HW) in config/).
struct SensorScale {
    double tracking_wheel_diameter_in = 0.0;
    double drive_wheel_diameter_in = 0.0;
    double drive_wheel_per_motor_rev = 0.0;  // Radumdrehungen je Umdrehung am Motorausgang (Übersetzung)
    int parallel_sign = 1;                   // +1/-1: Drehrichtung des Sensors gegenüber "Roboter fährt vorwärts"
    int perpendicular_sign = 1;              // +1/-1: gegenüber "Roboter fährt nach links"
    int imu_sign = 1;                        // +1/-1: gegenüber "gegen den Uhrzeigersinn positiv"
    int parallel2_sign = 0;  // wie parallel_sign für das zweite Parallelrad; nur mit parallel_count = 2 geprüft
    int imu2_sign = 0;       // wie imu_sign für die zweite IMU; nur mit imu_count = 2 geprüft
};

// Zweites Parallelrad (D-28, ADR-057). enabled kommt in config/ aus sensors.parallel_count == 2 (eine Quelle). y_in: Lage des
// zweiten Rads (links positiv); das erste liegt bei odometry.geometry.parallel_y_in. Ohne zweites Rad nicht geprüft.
struct ParallelPairConfig {
    bool enabled = false;
    double y_in = 0.0;
};

// Zweite IMU (D-19, ADR-055). enabled kommt in config/ aus sensors.imu_count == 2 (eine Quelle). Ohne zweite IMU werden
// imu2_sign und disagree_deg nicht geprüft und ImuPair nicht benutzt (das Heading der IMU geht unverändert durch).
struct ImuPairConfig {
    bool enabled = false;
    double disagree_deg = 0.0;  // Abstand der beiden IMUs, ab dem eine ausscheidet (ImuPairParams)
};

// GPS (D-20, ADR-016-Nachtrag). enabled kommt in config/ aus sensors.has_gps (eine Quelle). Ohne GPS werden mount und fusion
// nicht geprüft (nicht gemessene Werte stören dann nicht).
struct GpsConfig {
    bool enabled = false;
    GpsMount mount{};
    GpsFusionParams fusion{};
};

struct LocalizationConfig {
    SensorScale scale;
    FallbackOdometryParams odometry;
    // Timeout des Reset-Wunschs in Steuertakten: so lange wird auf gültige Rohwerte aller Quellen gewartet (z. B. IMU-
    // Kalibrierung); danach genügen gültige Antriebsencoder, die übrigen Quellen gelten als ausgefallen (Rückfall).
    int reset_wait_cycles = 0;
    GpsConfig gps{};
    double cycle_s = 0.0;  // Steuertakt in Sekunden (Tempo der Odometrie für die GPS-Tempo-Grenze)
    ParallelPairConfig parallel2{};
    ImuPairConfig imu2{};
};

// Geräte der Lokalisierung; nullptr = noch nicht angelegt (Port offen). Antrieb: je Seite ein Encoder (MotorGroup, D-31).
struct LocalizationDevices {
    const hal::Motor* left = nullptr;
    const hal::Motor* right = nullptr;
    const hal::RotationSensor* parallel = nullptr;
    const hal::RotationSensor* perpendicular = nullptr;
    const hal::Imu* imu = nullptr;
    const hal::Gps* gps = nullptr;                   // nur mit has_gps nötig
    const hal::RotationSensor* parallel2 = nullptr;  // nur mit parallel_count = 2 nötig
    const hal::Imu* imu2 = nullptr;                  // nur mit imu_count = 2 nötig

    bool complete(bool with_gps = false, bool with_imu2 = false) const {
        return left && right && parallel && perpendicular && imu && (!with_gps || gps) && (!with_imu2 || imu2);
    }
    // Alle Geräte, die diese Ausstattung braucht (benannt statt weiterer Bool-Parameter).
    bool complete(const SensorSuite& s) const {
        return complete(s.has_gps, s.imu_count == 2) && (s.parallel_count < 2 || parallel2);
    }
};

inline LocalizationInputs read_localization_inputs(const LocalizationDevices& d, const SensorScale& s,
                                                   const GpsMount& mount = {}) {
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
    in.parallel2_valid = d.parallel2 && d.parallel2->connected();
    if (in.parallel2_valid)
        in.parallel2_in = s.parallel2_sign * d.parallel2->position_deg() * track_in_per_deg;
    in.perpendicular_valid = d.perpendicular && d.perpendicular->connected();
    if (in.perpendicular_valid)
        in.perpendicular_in = s.perpendicular_sign * d.perpendicular->position_deg() * track_in_per_deg;
    in.imu_valid = d.imu && d.imu->connected() && !d.imu->calibrating();
    if (in.imu_valid)
        in.imu_heading_deg = s.imu_sign * d.imu->heading_deg();
    in.imu2_valid = d.imu2 && d.imu2->connected() && !d.imu2->calibrating();
    if (in.imu2_valid)
        in.imu2_heading_deg = s.imu2_sign * d.imu2->heading_deg();
    if (d.gps)
        in.gps = gps_center_reading(d.gps->read(), mount);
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
        : ready_(valid(c)),
          wait_cycles_(c.reset_wait_cycles),
          gps_enabled_(c.gps.enabled),
          par2_enabled_(c.parallel2.enabled),
          imu2_enabled_(c.imu2.enabled),
          cycle_s_(c.cycle_s),
          odo_(odometry_params(c)),
          fusion_(c.gps.fusion),
          pars_(pair_params(c)),
          imus_(ImuPairParams{c.odometry.drive, c.imu2.disagree_deg}) {}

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
        const double heading0 = reset_imus(in, true, true);
        odo_.reset(pose, in.left_in, in.right_in, reset_parallel(in, true, true, heading0), in.perpendicular_in,
                   heading0);
        started_ = true;
        ++starts_;
        reset_pending_ = false;
        event_ = nullptr;
        suspect_event_ = false;
        reset_gps();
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
        suspect_event_ = false;
        par_event_ = nullptr;
        imu_event_ = nullptr;
        reset_gps();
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
        const int streaks_before = odo_.imu_suspect_streaks();
        const Pose before = odo_.pose();
        double heading_deg = in.imu_heading_deg;
        bool heading_valid = in.imu_valid && std::isfinite(in.imu_heading_deg);
        if (imu2_enabled_) {
            const bool was_single = imus_.reason() != ImuPairReason::none;
            imus_.update(last_left_in_, last_right_in_, in.imu_heading_deg, in.imu_valid, in.imu2_heading_deg,
                         in.imu2_valid);
            heading_deg = imus_.heading_deg();
            heading_valid = imus_.valid();
            if (!was_single && imus_.reason() != ImuPairReason::none)
                imu_event_ = imu_pair_token(imus_.reason());
        }
        double par_in = in.parallel_in;
        bool par_valid = in.parallel_valid;
        if (par2_enabled_) {
            const bool was_single = pars_.reason() != ParallelPairReason::none;
            pars_.update(in.parallel_in, in.parallel_valid, in.parallel2_in, in.parallel2_valid, last_left_in_,
                         last_right_in_, heading_deg, heading_valid);
            par_in = pars_.total_in();
            par_valid = pars_.valid();
            if (!was_single && pars_.reason() != ParallelPairReason::none)
                par_event_ = parallel_pair_token(pars_.reason());
        }
        odo_.update(last_left_in_, last_right_in_, par_in, par_valid, in.perpendicular_in, in.perpendicular_valid,
                    heading_deg, heading_valid);
        if (odo_.imu_suspect_streaks() != streaks_before)
            suspect_event_ = true;
        if (!was_degraded && odo_.degraded())
            event_ = fallback_token(odo_.fallback_reason());
        if (gps_enabled_) {
            // Tempo aus der Odometrie (wie in der Simulation, ADR-016), nicht aus dem GPS.
            const double speed_in_s =
                std::hypot(odo_.pose().x_in - before.x_in, odo_.pose().y_in - before.y_in) / cycle_s_;
            last_gps_ = in.gps;
            fusion_.update(odo_.pose(), in.gps, speed_in_s);
            gps_events_.observe(fusion_.last_result());
        }
    }

    // Pose, die der Roboter benutzt: Odometrie, mit GPS (has_gps) korrigiert.
    const Pose& pose() const { return gps_enabled_ && started_ ? fusion_.pose() : odo_.pose(); }
    const Pose& odometry_pose() const { return odo_.pose(); }

    // Wand-Reset (D-21, ADR-056): f aus wall_fix() auf pose(). Angenommen -> die benutzte Pose rückt auf f.axis um f.jump_in;
    // Bezugswerte, Rückfall und GPS-Korrektur bleiben. false (nichts geändert): nicht gestartet, abgelehnt oder unsinnig.
    bool apply_wall_fix(const WallFix& f) {
        if (!started_ || f.result != WallResult::accepted || f.axis == WallAxis::none || !std::isfinite(f.jump_in))
            return false;
        return f.axis == WallAxis::x ? shift_pose(f.jump_in, 0.0) : shift_pose(0.0, f.jump_in);
    }

    // Verschiebt die benutzte Pose um (dx, dy) Zoll; Heading, Bezugswerte, Rückfall und GPS-Korrektur bleiben (wie beim
    // Wand-Reset; auch für den Partikelfilter, D-22). false (nichts geändert): nicht gestartet oder nicht endlich.
    bool shift_pose(double dx_in, double dy_in) {
        if (!started_ || !std::isfinite(dx_in) || !std::isfinite(dy_in))
            return false;
        Pose p = odo_.pose();
        p.x_in += dx_in;
        p.y_in += dy_in;
        odo_.set_pose(p);
        if (gps_enabled_)
            fusion_.follow(odo_.pose());
        return true;
    }
    // Zählt die Starts (reset(), start_degraded()): wer eine Pose über Läufe hinweg mitführt, erkennt so den neuen Lauf.
    unsigned start_count() const { return starts_; }
    GpsResult gps_result() const { return gps_enabled_ ? fusion_.last_result() : GpsResult::no_data; }
    // GPS-Messung des letzten Takts (Drehmittelpunkt); valid = false ohne GPS oder ohne Messung.
    const GpsReading& last_gps() const { return last_gps_; }
    bool degraded() const { return odo_.degraded(); }
    TrackedFallbackReason fallback_reason() const { return odo_.fallback_reason(); }
    // Verdachtstakte des IMU seit dem Reset (D-26, Diagnose: Seitenungleichheit der Antriebsencoder).
    int imu_suspect_cycles() const { return odo_.imu_suspect_cycles(); }

    // Token für das Log, bis clear_event() bestätigt, dass es aufgezeichnet ist (nicht jeder Takt ist ein Logtakt, und
    // record() kann scheitern). nullptr = nichts offen.
    const char* pending_event() const { return event_; }
    // Offenes ODO:SUSPECT (D-26): seit der letzten Logzeile ist ein IMU-Verdacht wirksam geworden, der Kurs kommt in
    // diesen Takten aus den Antriebsencodern. Steht vor einem ODO:FALLBACK derselben Zeile.
    const char* pending_suspect_event() const { return suspect_event_ ? "ODO:SUSPECT" : nullptr; }
    // Offenes GPS-Token (letzter Wechsel des Ergebnisses, ohne no_data); nur mit has_gps.
    const char* pending_gps_event() const { return gps_events_.pending(); }
    // Offenes Token ODO:SINGLE:… (nur noch ein Parallelrad, einmal je Lauf); nur mit parallel_count = 2.
    const char* pending_parallel_event() const { return par_event_; }
    ParallelPairReason parallel_pair_reason() const {
        return par2_enabled_ ? pars_.reason() : ParallelPairReason::none;
    }
    // Offenes Token IMU:SINGLE:… (nur noch eine IMU, einmal je Lauf); nur mit imu_count = 2.
    const char* pending_imu_event() const { return imu_event_; }
    // Grund, warum nur noch eine IMU benutzt wird; none mit einer IMU oder solange beide gut sind.
    ImuPairReason imu_pair_reason() const { return imu2_enabled_ ? imus_.reason() : ImuPairReason::none; }
    // Alle Token sind aufgezeichnet.
    void clear_event() {
        event_ = nullptr;
        par_event_ = nullptr;
        imu_event_ = nullptr;
        suspect_event_ = false;
        gps_events_.clear();
    }

private:
    // Wartezeit abgelaufen: Start auf den Antriebsencodern. Ungültige Quellen bekommen einen neutralen Bezugswert; das
    // folgende update() mit denselben Rohwerten sieht ihre Flags und schaltet die FallbackOdometry in den Rückfall.
    void start_degraded(const LocalizationInputs& in) {
        if (!in.drive_valid || !std::isfinite(in.left_in) || !std::isfinite(in.right_in))
            return;  // ohne Encoder gibt es keinen Rückfall darunter: weiter warten
        const bool par_ok = in.parallel_valid && std::isfinite(in.parallel_in);
        const bool perp_ok = in.perpendicular_valid && std::isfinite(in.perpendicular_in);
        const bool imu_ok = in.imu_valid && std::isfinite(in.imu_heading_deg);
        const bool par2_ok = in.parallel2_valid && std::isfinite(in.parallel2_in);
        const bool imu2_ok = in.imu2_valid && std::isfinite(in.imu2_heading_deg);
        last_left_in_ = in.left_in;
        last_right_in_ = in.right_in;
        const double heading0 = reset_imus(in, imu_ok, imu2_ok);
        odo_.reset(reset_pose_, in.left_in, in.right_in, reset_parallel(in, par_ok, par2_ok, heading0),
                   perp_ok ? in.perpendicular_in : 0.0, heading0);
        started_ = true;
        ++starts_;
        reset_pending_ = false;
        event_ = nullptr;
        suspect_event_ = false;
        reset_gps();
        LocalizationInputs same = in;
        same.parallel_valid = par_ok;
        same.parallel2_valid = par2_ok;
        same.perpendicular_valid = perp_ok;
        same.imu_valid = imu_ok;
        same.imu2_valid = imu2_ok;
        update(same);
    }

    // Neuer Lauf, Parallelrad-Seite: Bezugswert für die Odometrie. Ein Rad: sein Rohwert (0 wenn ungültig, wie bisher). Zwei:
    // ParallelPair mit dem benutzten Heading zurücksetzen (Summe 0); ist eins ungültig, steht sein Token sofort an.
    double reset_parallel(const LocalizationInputs& in, bool par_ok, bool par2_ok, double heading_deg) {
        par_event_ = nullptr;
        if (!par2_enabled_)
            return par_ok ? in.parallel_in : 0.0;
        pars_.reset(in.parallel_in, par_ok, in.parallel2_in, par2_ok, in.left_in, in.right_in, heading_deg);
        par_event_ = parallel_pair_token(pars_.reason());
        return 0.0;
    }
    // Odometrie: mit zwei Parallelrädern rechnet sie mit dem virtuellen Rad bei y_mid.
    static FallbackOdometryParams odometry_params(const LocalizationConfig& c) {
        FallbackOdometryParams o = c.odometry;
        if (c.parallel2.enabled)
            o.geometry.parallel_y_in = (c.odometry.geometry.parallel_y_in + c.parallel2.y_in) / 2.0;
        return o;
    }
    static ParallelPairParams pair_params(const LocalizationConfig& c) {
        return ParallelPairParams{
            c.odometry.geometry.parallel_y_in, c.parallel2.y_in,       c.odometry.drive.track_width_in,
            c.odometry.drive.jump_deg,         c.odometry.jump_in,     c.odometry.still_wheel_in,
            c.odometry.still_drive_in,         c.odometry.still_cycles};
    }

    // Neuer Lauf, IMU-Seite: Bezugs-Heading für die Odometrie. Eine IMU: ihr Rohwert unverändert (0 wenn ungültig, wie
    // bisher). Zwei: ImuPair zurücksetzen; ist eine ungültig, steht ihr Token sofort an (die andere läuft allein weiter).
    double reset_imus(const LocalizationInputs& in, bool imu_ok, bool imu2_ok) {
        imu_event_ = nullptr;
        if (!imu2_enabled_)
            return imu_ok ? in.imu_heading_deg : 0.0;
        imus_.reset(in.left_in, in.right_in, in.imu_heading_deg, imu_ok, in.imu2_heading_deg, imu2_ok);
        imu_event_ = imu_pair_token(imus_.reason());
        return imus_.valid() ? imus_.heading_deg() : 0.0;
    }

    // Neuer Lauf: Korrektur, letzte Messung und offenes Token verwerfen; pose() = Odometrie-Pose bis zur ersten Messung.
    void reset_gps() {
        fusion_.reset();
        if (started_)
            fusion_.update(odo_.pose(), GpsReading{}, 0.0);
        gps_events_.reset();
        last_gps_ = GpsReading{};
    }

    bool all_valid(const LocalizationInputs& in) const {
        return in.drive_valid && in.parallel_valid && in.perpendicular_valid && in.imu_valid &&
               std::isfinite(in.left_in) && std::isfinite(in.right_in) && std::isfinite(in.parallel_in) &&
               std::isfinite(in.perpendicular_in) && std::isfinite(in.imu_heading_deg) &&
               (!par2_enabled_ || (in.parallel2_valid && std::isfinite(in.parallel2_in))) &&
               (!imu2_enabled_ || (in.imu2_valid && std::isfinite(in.imu2_heading_deg)));
    }
    static double finite_or(double v, double fallback, bool valid) { return valid && std::isfinite(v) ? v : fallback; }
    static bool pos(double v) { return std::isfinite(v) && v > 0.0; }
    static bool sign(int s) { return s == 1 || s == -1; }
    static bool gain(double v) { return std::isfinite(v) && v >= 0.0 && v <= 1.0; }
    static bool gps_valid(const GpsConfig& g) {
        if (!g.enabled)
            return true;
        const GpsFusionParams& f = g.fusion;
        return gps_mount_valid(g.mount) && pos(f.max_error_in) && pos(f.max_speed_in_s) && pos(f.gate_in) &&
               gain(f.position_gain) && gain(f.heading_gain) && f.resync_samples > 0;
    }
    // Zweites Parallelrad: Vorzeichen gemessen, Lage endlich und nicht dieselbe wie Rad 1 (sonst kein Paar).
    static bool parallel2_valid(const LocalizationConfig& c) {
        return !c.parallel2.enabled || (sign(c.scale.parallel2_sign) && std::isfinite(c.parallel2.y_in) &&
                                        c.parallel2.y_in != c.odometry.geometry.parallel_y_in);
    }

    static bool imu2_valid(const LocalizationConfig& c) {
        return !c.imu2.enabled || (sign(c.scale.imu2_sign) && pos(c.imu2.disagree_deg));
    }
    static bool valid(const LocalizationConfig& c) {
        const SensorScale& s = c.scale;
        const FallbackOdometryParams& o = c.odometry;
        return pos(s.tracking_wheel_diameter_in) && pos(s.drive_wheel_diameter_in) &&
               pos(s.drive_wheel_per_motor_rev) && sign(s.parallel_sign) && sign(s.perpendicular_sign) &&
               sign(s.imu_sign) && std::isfinite(o.geometry.parallel_y_in) &&
               std::isfinite(o.geometry.perpendicular_x_in) && pos(o.drive.track_width_in) && pos(o.drive.jump_deg) &&
               pos(o.drive.still_imu_deg) && pos(o.drive.still_encoder_deg) && o.drive.still_cycles > 0 &&
               o.drive.suspect_min_cycles >= 1 && o.drive.suspect_min_cycles <= o.drive.still_cycles &&
               pos(o.jump_in) && pos(o.still_wheel_in) && pos(o.still_drive_in) && o.still_cycles > 0 &&
               c.reset_wait_cycles > 0 && pos(c.cycle_s) && gps_valid(c.gps) && parallel2_valid(c) && imu2_valid(c);
    }

    bool ready_;
    int wait_cycles_;
    bool gps_enabled_;
    bool par2_enabled_;
    bool imu2_enabled_;
    double cycle_s_;
    bool started_ = false;
    unsigned starts_ = 0;
    bool reset_pending_ = false;
    int reset_waited_ = 0;
    Pose reset_pose_;
    FallbackOdometry odo_;
    GpsFusion fusion_;
    ParallelPair pars_;
    ImuPair imus_;
    GpsEventTracker gps_events_;
    GpsReading last_gps_{};
    double last_left_in_ = 0.0;
    double last_right_in_ = 0.0;
    const char* event_ = nullptr;
    const char* par_event_ = nullptr;
    const char* imu_event_ = nullptr;
    bool suspect_event_ = false;
};

// Logzeile des Steuer-Tasks (D-18, D-19, D-20): Pose (falls gestartet) und GPS-Messung des Takts eintragen, offene Token
// (zweite IMU weg, Verdacht, Rückfall, GPS-Wechsel) anhängen, aufzeichnen. Die Token werden nur gelöscht, wenn die Zeile
// wirklich angenommen wurde; sonst stehen sie in der nächsten Logzeile.
// Log: alles mit bool record(const LogRecord&), z. B. Logger<N>.
template <typename Log>
bool record_with_localization(Log& log, LogRecord& rec, Localization& loc) {
    if (loc.started()) {
        rec.x_in = loc.pose().x_in;
        rec.y_in = loc.pose().y_in;
        rec.h_deg = loc.pose().heading_deg;
    }
    const GpsReading& g = loc.last_gps();
    if (g.valid) {
        rec.gx_in = g.x_in;
        rec.gy_in = g.y_in;
        rec.gh_deg = g.heading_deg;
        rec.g_err_in = g.error_in;
    }
    const char* imu_token = loc.pending_imu_event();
    const char* par_token = loc.pending_parallel_event();
    const char* suspect_token = loc.pending_suspect_event();
    const char* token = loc.pending_event();
    const char* gps_token = loc.pending_gps_event();
    LogRecord::append_event(rec.event, imu_token);
    LogRecord::append_event(rec.event, par_token);
    LogRecord::append_event(rec.event, suspect_token);
    LogRecord::append_event(rec.event, token);
    LogRecord::append_event(rec.event, gps_token);
    const bool ok = log.record(rec);
    if (ok && (imu_token || par_token || suspect_token || token || gps_token))
        loc.clear_event();
    return ok;
}

}  // namespace frostbyte
