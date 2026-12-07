#include <string>
#include <vector>

#include "doctest/doctest.h"
#include "hal/sim/sim_log_sink.hpp"
#include "util/health_log.hpp"

using namespace frostbyte;

// F-11: Health-Warnungen ins Log. Fake statt Logger: accept = false steht für eine volle Schlange.
namespace {

struct FakeLog {
    bool accept = true;
    std::vector<std::string> events;  // nur angenommene Zeilen
    bool record(const LogRecord& r) {
        if (accept)
            events.emplace_back(r.event);
        return accept;
    }
};

struct FakeMonitor {
    const char* event_token(const HealthStatus& s, char* buf, std::size_t n) const {
        const char* name = s.motor_index == 1 ? "Claw" : "Lift";
        switch (s.warning) {
            case HealthWarning::motor_lost: std::snprintf(buf, n, "HEALTH:MOTOR_LOST:%s", name); break;
            case HealthWarning::motor_hot: std::snprintf(buf, n, "HEALTH:MOTOR_HOT:%s", name); break;
            case HealthWarning::battery_low: std::snprintf(buf, n, "HEALTH:BATTERY_LOW"); break;
            case HealthWarning::cycle_overrun: std::snprintf(buf, n, "HEALTH:CYCLE_OVERRUN"); break;
            case HealthWarning::none: buf[0] = '\0'; break;
        }
        return buf;
    }
};

HealthStatus status(HealthWarning w, int motor = -1) {
    HealthStatus s;
    s.warning = w;
    s.motor_index = motor;
    return s;
}

const HealthStatus ok = status(HealthWarning::none);
const HealthStatus lost_lift = status(HealthWarning::motor_lost, 0);

struct Rig {
    FakeLog log;
    FakeMonitor monitor;
    HealthLog<FakeLog, FakeMonitor> health{log, monitor};
    bool row(const char* event = "") {
        LogRecord r;
        LogRecord::set_text(r.event, event);
        return health.record(r);
    }
    std::string all() const {
        std::string out;
        for (const auto& e : log.events)
            if (!e.empty())
                out += (out.empty() ? "" : "|") + e;
        return out;
    }
};

}  // namespace

TEST_CASE("HealthLog: ohne Warnung kein Token, auch kein HEALTH:OK") {
    Rig rig;
    rig.health.observe(ok);
    CHECK(rig.row());
    CHECK(rig.all().empty());
}

TEST_CASE("HealthLog: Warnung kommt und geht -> je genau ein Token, auch bei kurz voller Schlange") {
    Rig rig;
    rig.log.accept = false;
    rig.health.observe(lost_lift);
    CHECK_FALSE(rig.row());
    rig.health.observe(lost_lift);
    CHECK_FALSE(rig.row());
    rig.log.accept = true;
    rig.health.observe(lost_lift);
    CHECK(rig.row());
    rig.health.observe(lost_lift);
    CHECK(rig.row());
    rig.health.observe(ok);
    CHECK(rig.row());
    rig.health.observe(ok);
    CHECK(rig.row());
    CHECK(rig.all() == "HEALTH:MOTOR_LOST:Lift|HEALTH:OK");
}

TEST_CASE("HealthLog: kommt und geht ganz, während die Schlange voll ist -> beide Token in Reihenfolge") {
    Rig rig;
    rig.log.accept = false;
    rig.health.observe(lost_lift);
    CHECK_FALSE(rig.row());
    rig.health.observe(ok);
    CHECK_FALSE(rig.row());
    rig.log.accept = true;
    CHECK(rig.row());
    CHECK(rig.row());
    CHECK(rig.all() == "HEALTH:MOTOR_LOST:Lift;HEALTH:OK");
}

TEST_CASE("HealthLog: anderer Motor oder andere Warnung ist ein neues Token") {
    Rig rig;
    rig.health.observe(lost_lift);
    rig.row();
    rig.health.observe(status(HealthWarning::motor_lost, 1));
    rig.row();
    rig.health.observe(status(HealthWarning::battery_low));
    rig.row();
    CHECK(rig.all() == "HEALTH:MOTOR_LOST:Lift|HEALTH:MOTOR_LOST:Claw|HEALTH:BATTERY_LOW");
}

TEST_CASE("HealthLog: neuer Lauf schreibt eine aktive Warnung erneut, neben dem PHASE-Token") {
    Rig rig;
    rig.health.observe(lost_lift);
    rig.row();
    rig.health.new_run();
    rig.health.observe(lost_lift);
    rig.row("PHASE:DRIVER");
    CHECK(rig.log.events.back() == "PHASE:DRIVER;HEALTH:MOTOR_LOST:Lift");
}

TEST_CASE("HealthLog: neuer Lauf verwirft offene Token des alten Laufs, ohne HEALTH:OK") {
    Rig rig;
    rig.log.accept = false;
    rig.health.observe(lost_lift);
    rig.row();
    rig.health.new_run();
    rig.log.accept = true;
    rig.health.observe(ok);
    rig.row("PHASE:DRIVER");
    CHECK(rig.all() == "PHASE:DRIVER");
}

TEST_CASE("HealthLog: Token, das nicht mehr ganz ins Feld passt, wird nicht gekürzt, sondern verschoben") {
    Rig rig;
    const std::string full(LogRecord::event_len - 10, 'x');  // Platz für 8 Zeichen
    rig.health.observe(status(HealthWarning::battery_low));
    CHECK(rig.row(full.c_str()));
    CHECK(rig.log.events.back() == full);
    CHECK(rig.row());
    CHECK(rig.log.events.back() == "HEALTH:BATTERY_LOW");
    CHECK(rig.row());
    CHECK(rig.log.events.back().empty());
}

TEST_CASE("HealthLog: Token passt genau ins Feld") {
    Rig rig;
    const std::string token = "HEALTH:BATTERY_LOW";
    const std::string head(LogRecord::event_len - 1 - 1 - token.size(), 'x');  // Nullbyte und ';'
    rig.health.observe(status(HealthWarning::battery_low));
    rig.row(head.c_str());
    CHECK(rig.log.events.back() == head + ";" + token);
}

TEST_CASE("HealthLog: Überlauf der offenen Wechsel behält Anfang und Endzustand") {
    Rig rig;
    rig.log.accept = false;
    for (int i = 0; i < 20; ++i) {
        rig.health.observe(lost_lift);
        rig.health.observe(ok);
    }
    rig.log.accept = true;
    for (int i = 0; i < 20; ++i)
        rig.row();
    const std::string all = rig.all();
    CHECK(all.rfind("HEALTH:MOTOR_LOST:Lift", 0) == 0);
    REQUIRE(all.size() >= 9);
    CHECK(all.substr(all.size() - 9) == "HEALTH:OK");
}

TEST_CASE("SharedHealth: Warnung und Motor kommen zusammen an, auch Index -1") {
    SharedHealth shared;
    CHECK(shared.load().warning == HealthWarning::none);
    CHECK(shared.load().motor_index == -1);
    shared.publish(status(HealthWarning::motor_hot, 7));
    CHECK(shared.load().warning == HealthWarning::motor_hot);
    CHECK(shared.load().motor_index == 7);
    shared.publish(status(HealthWarning::battery_low));
    CHECK(shared.load().warning == HealthWarning::battery_low);
    CHECK(shared.load().motor_index == -1);
}

TEST_CASE("HealthLog mit echtem Logger: volle Schlange -> Token genau einmal in der Datei, in Reihenfolge") {
    hal::MemoryLogSink sink;
    Logger<1> log("stacker", "b");
    REQUIRE(log.open(sink));
    FakeMonitor monitor;
    HealthLog<Logger<1>, FakeMonitor> health(log, monitor);
    LogRecord r;
    health.observe(lost_lift);
    CHECK(health.record(r));  // Schlange (1) jetzt voll
    health.observe(ok);
    CHECK_FALSE(health.record(r));  // abgelehnt, OK bleibt offen
    log.drain(sink);
    CHECK(health.record(r));
    log.drain(sink);

    const std::string all = sink.contents();
    const std::size_t lost_at = all.find("HEALTH:MOTOR_LOST:Lift");
    const std::size_t ok_at = all.find("HEALTH:OK;LOGDROP:1");
    REQUIRE(lost_at != std::string::npos);
    REQUIRE(ok_at != std::string::npos);
    CHECK(lost_at < ok_at);
    CHECK(all.find("HEALTH:MOTOR_LOST", lost_at + 1) == std::string::npos);
    CHECK(all.find("HEALTH:OK", ok_at + 1) == std::string::npos);
}
