#include <cmath>
#include <cstdint>

#include "core/rng.hpp"
#include "doctest/doctest.h"

// D-22: eigener, plattformunabhängiger Zufallsgenerator in lib/ (kein std::normal_distribution: dessen Folge hängt von der
// Standardbibliothek ab und bräche "gleicher Seed = byte-gleiches Ergebnis").
using namespace frostbyte;

TEST_CASE("Rng: splitmix64 liefert die bekannten Referenzwerte") {
    Rng r(0);
    CHECK(r.next() == 0xE220A8397B1DCDAFull);
    CHECK(r.next() == 0x6E789E6AA1B965F4ull);
    CHECK(r.next() == 0x06C45D188009454Full);
}

TEST_CASE("Rng: gleicher Seed gibt gleiche Folge, anderer Seed eine andere") {
    Rng a(42), b(42), c(43);
    bool differs = false;
    for (int i = 0; i < 100; ++i) {
        const auto x = a.next();
        CHECK(x == b.next());
        if (x != c.next())
            differs = true;
    }
    CHECK(differs);
}

TEST_CASE("Rng: uniform liegt in [0, 1) mit Mittel 0,5") {
    Rng r(7);
    double sum = 0.0;
    const int n = 20000;
    for (int i = 0; i < n; ++i) {
        const double u = r.uniform();
        REQUIRE(u >= 0.0);
        REQUIRE(u < 1.0);
        sum += u;
    }
    CHECK(sum / n == doctest::Approx(0.5).epsilon(0.02));
}

TEST_CASE("Rng: gaussian hat Mittel 0 und Streuung 1, immer endlich") {
    Rng r(11);
    double sum = 0.0, sq = 0.0;
    const int n = 40000;
    for (int i = 0; i < n; ++i) {
        const double g = r.gaussian();
        REQUIRE(std::isfinite(g));
        sum += g;
        sq += g * g;
    }
    CHECK(sum / n == doctest::Approx(0.0).epsilon(0.05));
    CHECK(std::sqrt(sq / n) == doctest::Approx(1.0).epsilon(0.03));
}

TEST_CASE("Rng: gaussian zieht je Aufruf gleich viel Zufall (Folge hängt nicht vom Wert ab)") {
    Rng a(5), b(5);
    for (int i = 0; i < 50; ++i)
        a.gaussian();
    for (int i = 0; i < 50; ++i)
        b.uniform(), b.uniform();
    CHECK(a.next() == b.next());
}
