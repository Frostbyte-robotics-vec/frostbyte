#pragma once

#include <cmath>
#include <cstdint>

// Deterministischer Zufallsgenerator für lib/ (D-22, ADR-058): splitmix64, ohne PROS und ohne Standard-Verteilungen
// (deren Folge unterscheidet sich zwischen libc++ und libstdc++, das bräche "gleicher Seed = byte-gleiches Ergebnis").
// Kein dynamischer Speicher. sim/rng.hpp bleibt unverändert (sonst verschieben sich die Ströme der Simulation).
namespace frostbyte {

class Rng {
public:
    explicit Rng(std::uint64_t seed = 0) : state_(seed) {}

    std::uint64_t next() {
        state_ += 0x9E3779B97F4A7C15ull;
        std::uint64_t z = state_;
        z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
        z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
        return z ^ (z >> 31);
    }

    // Gleichverteilt in [0, 1): obere 53 Bit.
    double uniform() { return static_cast<double>(next() >> 11) * (1.0 / 9007199254740992.0); }

    // Normalverteilt (Mittel 0, Streuung 1), Box-Muller; genau zwei uniform() je Aufruf, der Wert wird nicht zwischengespeichert.
    double gaussian() {
        constexpr double two_pi = 6.283185307179586476925286766559;
        const double u1 = 1.0 - uniform();  // (0, 1]: log(0) ausgeschlossen
        const double u2 = uniform();
        return std::sqrt(-2.0 * std::log(u1)) * std::cos(two_pi * u2);
    }

private:
    std::uint64_t state_;
};

}  // namespace frostbyte
