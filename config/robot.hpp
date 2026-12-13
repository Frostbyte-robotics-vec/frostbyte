#pragma once

// Waehlt die Konfiguration des Zielroboters. Das Define setzt das Makefile (make ROBOT=robot_a | robot_b).
// Unterschiede zwischen den Robotern stehen nur in config/robot_a.hpp und config/robot_b.hpp.
#if defined(FROSTBYTE_ROBOT_ROBOT_A)
#include "config/robot_a.hpp"
#elif defined(FROSTBYTE_ROBOT_ROBOT_B)
#include "config/robot_b.hpp"
#else
#error "Kein Zielroboter: make ROBOT=robot_a oder make ROBOT=robot_b"
#endif

// Die Header der Roboter liegen in config::robot_a bzw. config::robot_b (beide gleichzeitig einbindbar, z. B. in Tests);
// hier wird der gewählte Roboter nach config:: übernommen.
namespace config {
#if defined(FROSTBYTE_ROBOT_ROBOT_A)
using namespace robot_a;
#else
using namespace robot_b;
#endif
}  // namespace config
