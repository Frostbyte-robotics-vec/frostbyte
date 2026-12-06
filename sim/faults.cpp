#include "sim/faults.hpp"

#include <cmath>
#include <stdexcept>

#include "sim/rng.hpp"

namespace frostbyte::sim {

namespace {

double non_negative(const Json& f, const char* key, const std::string& where) {
    const Json* v = f.find(key);
    if (v == nullptr)
        throw std::runtime_error("sim_params " + where + "." + key + " fehlt (fehlerquellen.aktiv = true)");
    const double x = v->as_number();
    if (!std::isfinite(x) || x < 0.0)
        throw std::runtime_error("sim_params " + where + "." + key + " darf nicht negativ sein");
    return x;
}

constexpr std::uint64_t asymmetry_id = 4;  // Ströme 1–3: Odometrie, IMU, GPS (sensor_models.cpp)

}  // namespace

FaultParams load_fault_params(const Json& params, const std::string& robot, int schritt_ms) {
    FaultParams out;
    const Json* f = params.at("roboter").at(robot).find("fehlerquellen");
    if (f == nullptr || !f->at("aktiv").as_bool())
        return out;
    const std::string where = "roboter." + robot + ".fehlerquellen";
    const double totzeit = non_negative(*f, "totzeit_ms", where);
    out.totzeit_ms = static_cast<int>(std::lround(totzeit));
    if (static_cast<double>(out.totzeit_ms) != totzeit || (schritt_ms > 0 && out.totzeit_ms % schritt_ms != 0))
        throw std::runtime_error("sim_params " + where + ".totzeit_ms muss ein Vielfaches von schritt_ms sein");
    out.asymmetrie = non_negative(*f, "asymmetrie", where);
    if (out.asymmetrie >= 0.5)
        throw std::runtime_error("sim_params " + where + ".asymmetrie muss kleiner als 0,5 sein");
    out.encoder_aufloesung_in = non_negative(*f, "encoder_aufloesung_in", where);
    out.imu_aufloesung_deg = non_negative(*f, "imu_aufloesung_deg", where);
    out.akku_einbruch_V_pro_V = non_negative(*f, "akku_einbruch_V_pro_V", where);
    out.dreh_reibung_V = non_negative(*f, "dreh_reibung_V", where);
    return out;
}

double draw_asymmetry(double max_fraction, std::uint64_t seed) {
    if (max_fraction <= 0.0)
        return 0.0;
    Rng rng(Rng(seed ^ (asymmetry_id * 0xD1B54A32D192ED03ull)).next());
    return (2.0 * rng.uniform() - 1.0) * max_fraction;
}

}  // namespace frostbyte::sim
