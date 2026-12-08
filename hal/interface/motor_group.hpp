#pragma once

#include <algorithm>
#include <array>
#include <cmath>

#include "hal/interface/motor.hpp"

// Schicht 5: mehrere gekoppelte Motoren (eine Antriebsseite) als ein hal::Motor (D-31, ADR-061). Ohne PROS, fester Speicher.
//   Befehle          set_voltage_v() und stop() gehen an alle Motoren, auch an nicht erkannte (RuleGuard: Halt).
//   position_deg     Weg seit dem ersten Lesen: je Aufruf das Mittel der Wegstücke aller Motoren, die jetzt und beim
//                    vorigen Lesen gültig waren. Ein ausgefallener oder zurückkehrender Motor erzeugt keinen Sprung.
//   connected        mindestens ein Motor gültig; healthy_count() < size() zeigt einen Ausfall.
//   velocity         Mittel; temperature und current: Höchstwert (Schwellen gelten wie für einen Motor). Je gültige Motoren.
// Gültig = am Port erkannt und Position endlich. Nur ein Task darf connected()/position_deg() aufrufen (Steuer-Task).
namespace frostbyte::hal {

class MotorGroup : public Motor {
public:
    static constexpr int capacity = 6;

    // Beim Aufbau der Geräte, vor dem ersten Lesen. false: Gruppe voll.
    bool add(Motor& motor) {
        if (size_ == capacity)
            return false;
        slots_[size_++].motor = &motor;
        return true;
    }
    int size() const { return size_; }
    // Der einzelne Motor (0 <= i < size()), z. B. für den HealthMonitor (F-19); nach dem Aufbau unveränderlich.
    const Motor* member(int i) const { return slots_[i].motor; }
    int healthy_count() const {
        int n = 0;
        for (int i = 0; i < size_; ++i)
            n += valid(*slots_[i].motor) ? 1 : 0;
        return n;
    }

    void set_voltage_v(double volts) override {
        for (int i = 0; i < size_; ++i)
            slots_[i].motor->set_voltage_v(volts);
    }
    void stop() override {
        for (int i = 0; i < size_; ++i)
            slots_[i].motor->stop();
    }

    double position_deg() const override {
        sample();
        return position_deg_;
    }
    // Führt auch den Bezug nach: die Lokalisierung liest position_deg() nur, wenn connected() true ist.
    bool connected() const override { return sample() > 0; }

    double velocity_deg_s() const override {
        double sum = 0.0;
        int n = 0;
        for (int i = 0; i < size_; ++i)
            if (valid(*slots_[i].motor)) {
                sum += slots_[i].motor->velocity_deg_s();
                ++n;
            }
        return n ? sum / n : 0.0;
    }
    double temperature_c() const override { return highest(&Motor::temperature_c); }
    double current_a() const override { return highest(&Motor::current_a); }

private:
    struct Slot {
        Motor* motor = nullptr;
        double last_deg = 0.0;
        bool has_last = false;
    };

    static bool valid(const Motor& m) { return m.connected() && std::isfinite(m.position_deg()); }

    // Rückgabe: Zahl der gültigen Motoren.
    int sample() const {
        double sum = 0.0;
        int moved = 0;
        int healthy = 0;
        for (int i = 0; i < size_; ++i) {
            Slot& s = slots_[i];
            const double now_deg = s.motor->position_deg();
            if (!s.motor->connected() || !std::isfinite(now_deg)) {
                s.has_last = false;
                continue;
            }
            ++healthy;
            if (s.has_last) {
                sum += now_deg - s.last_deg;
                ++moved;
            }
            s.last_deg = now_deg;
            s.has_last = true;
        }
        if (moved)
            position_deg_ += sum / moved;
        return healthy;
    }

    double highest(double (Motor::*value)() const) const {
        double best = 0.0;
        for (int i = 0; i < size_; ++i)
            if (valid(*slots_[i].motor))
                best = std::max(best, (slots_[i].motor->*value)());
        return best;
    }

    mutable std::array<Slot, capacity> slots_{};
    mutable double position_deg_ = 0.0;
    int size_ = 0;
};

}  // namespace frostbyte::hal
