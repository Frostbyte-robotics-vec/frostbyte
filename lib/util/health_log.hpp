#pragma once

#include <array>
#include <cstddef>
#include <cstring>

#include "core/logger.hpp"
#include "util/health_monitor.hpp"

// Health-Warnungen ins Log (F-11, ADR-048 Nachtrag): sitzt im Steuer-Task vor dem Logger. observe() merkt jeden Wechsel
// der Warnung (Art oder Motor), record() hängt die offenen Token an das Feld event an und gibt die Zeile weiter. Ein Token
// gilt erst als geschrieben, wenn der Logger die Zeile angenommen hat; passt es nicht ganz ins Feld, kommt es in eine
// spätere Zeile. Verschwindet die Warnung, steht HEALTH:OK. Kein Blockieren, kein dynamischer Speicher.
namespace frostbyte {

// Log braucht record(const LogRecord&) -> bool (Logger), Monitor event_token(status, buf, n) (HealthMonitor).
template <class Log, class Monitor>
class HealthLog {
public:
    HealthLog(Log& log, const Monitor& monitor) : log_(log), monitor_(monitor) {}

    // Neuer Lauf (= neue Logdatei): offene Wechsel des alten Laufs verwerfen; eine noch aktive Warnung steht dadurch
    // erneut in der neuen Datei.
    void new_run() {
        count_ = 0;
        seen_ = HealthStatus{};
    }

    // Jeden Takt eines Laufs mit dem Stand aus SharedHealth.
    void observe(const HealthStatus& s) {
        if (same(s, seen_))
            return;
        seen_ = s;
        if (count_ < pending_.size()) {
            pending_[count_++] = s;
        } else if (same(s, pending_[count_ - 2])) {  // Überlauf: der neueste Eintrag weicht dem Endzustand ...
            --count_;
        } else {
            pending_[count_ - 1] = s;  // ... ohne dasselbe Token zweimal hintereinander zu schreiben
        }
    }

    // Anstelle von Log::record(). Passt auch als Log für record_with_localization(): dann stehen die Health-Token
    // hinter den Lokalisierungs-Token, und die Platzprüfung sieht das ganze Feld.
    bool record(const LogRecord& rec) {
        LogRecord copy = rec;
        std::size_t added = 0;
        while (added < count_ && append(copy, pending_[added]))
            ++added;
        if (!log_.record(copy))
            return false;
        for (std::size_t i = added; i < count_; ++i)
            pending_[i - added] = pending_[i];
        count_ -= added;
        return true;
    }

private:
    static constexpr std::size_t depth = 8;

    static bool same(const HealthStatus& a, const HealthStatus& b) {
        return a.warning == b.warning && a.motor_index == b.motor_index;
    }

    // false = passt nicht ganz. In ein leeres Feld wird immer geschrieben, damit nie ein Token alle folgenden aufhält.
    bool append(LogRecord& rec, const HealthStatus& s) const {
        char token[LogRecord::event_len];
        if (s.any())
            monitor_.event_token(s, token, sizeof token);
        else
            LogRecord::set_text(token, "HEALTH:OK");
        const std::size_t used = std::strlen(rec.event);
        if (used > 0 && used + 1 + std::strlen(token) >= sizeof rec.event)
            return false;
        LogRecord::append_event(rec.event, token);
        return true;
    }

    Log& log_;
    const Monitor& monitor_;
    std::array<HealthStatus, depth> pending_{};
    std::size_t count_ = 0;
    HealthStatus seen_{};
};

}  // namespace frostbyte
