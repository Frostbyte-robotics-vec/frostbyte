#pragma once

// Schicht 4: Bremsmodus des Antriebs nach einem Bremswunsch des MotionController (D-16, ADR-017-Nachtrag).
// off = kein brake(), nur 0 V (Verhalten vor D-16); sonst Motor::stop() mit diesem Modus (coast/brake/hold wie
// pros::v5::MotorBrake, Umrechnung nur in hal/pros). Eigene Datei, damit das Sim-Fahrmodell ihn ohne den
// MotionController kennt.
namespace frostbyte {

enum class DriveBrake { off, coast, brake, hold };

}  // namespace frostbyte
