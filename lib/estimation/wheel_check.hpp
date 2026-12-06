#pragma once

#include <cmath>

// Prüfung eines Tracking-Rads gegen seinen Erwartungswert aus den Antriebsencodern (ADR-018), gemeinsam benutzt von der
// FallbackOdometry (D-08) und dem Parallelrad-Paar (D-28). Ungültig und Sprung sofort, Stillstand nach still_cycles Takten in
// Folge (davor "Verdacht": dieser Takt soll das Rad schon nicht mehr benutzen).
namespace frostbyte {

struct WheelCheckParams {
    double jump_in = 0.0;         // Abweichung zum Erwartungswert in einem Takt, ab der das Rad als ausgefallen gilt
    double still_wheel_in = 0.0;  // Radweg je Takt darunter gilt als "steht" ...
    double still_drive_in = 0.0;  // ... wenn der Erwartungswert darüber liegt
    int still_cycles = 1;         // so viele Takte in Folge = eingefroren
};

enum class WheelVerdict { ok, suspect, invalid, jump, stall };

// measured_in: Radweg dieses Takts; finite: Messung gültig und endlich. still zählt die Stillstandstakte (Zustand je Rad).
inline WheelVerdict check_wheel(bool finite, double measured_in, double expected_in, const WheelCheckParams& p,
                                int& still) {
    if (!finite)
        return WheelVerdict::invalid;
    if (std::fabs(measured_in - expected_in) > p.jump_in)
        return WheelVerdict::jump;
    if (std::fabs(expected_in) > p.still_drive_in && std::fabs(measured_in) < p.still_wheel_in)
        return ++still >= p.still_cycles ? WheelVerdict::stall : WheelVerdict::suspect;
    still = 0;
    return WheelVerdict::ok;
}

}  // namespace frostbyte
