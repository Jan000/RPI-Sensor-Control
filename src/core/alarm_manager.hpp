#pragma once

#include <map>
#include <string>
#include <vector>

#include "core/events.hpp"
#include "core/executor.hpp"
#include "core/ports.hpp"

namespace destillator {

/// Aktive Alarme, Quittierung und Push-Benachrichtigungen. Läuft auf dem Core-Executor.
/// Sensorstörungen erzeugen automatisch einen Alarm "fault:<kanal>".
class AlarmManager {
public:
    AlarmManager(Executor& executor, EventBus& bus, AlarmLog& log, Notifier& notifier,
                 Duration renotifyCooldown);
    ~AlarmManager();
    AlarmManager(const AlarmManager&) = delete;
    AlarmManager& operator=(const AlarmManager&) = delete;
    AlarmManager(AlarmManager&&) = delete;
    AlarmManager& operator=(AlarmManager&&) = delete;

    /// Löst einen Alarm aus (ohne Wirkung, wenn unter ``key`` bereits einer aktiv ist).
    void raise(const std::string& key, const std::string& title, const std::string& message,
               Severity severity, bool notify);
    /// Hebt den Alarm unter ``key`` auf.
    void clear(const std::string& key, const std::string& message, bool notify);
    /// Quittiert einen aktiven Alarm; false, wenn unbekannt.
    bool acknowledge(std::int64_t id);

    [[nodiscard]] std::vector<Alarm> active() const;
    [[nodiscard]] bool isActive(const std::string& key) const { return active_.contains(key); }

private:
    void onChannel(const ChannelState& state);
    void send(const std::string& key, Notification notification);

    Executor& executor_;
    EventBus& bus_;
    AlarmLog& log_;
    Notifier& notifier_;
    Duration cooldown_;
    EventBus::SubscriptionId subscription_;
    std::map<std::string, Alarm> active_;
    std::map<std::string, SteadyTime> lastNotified_;
};

}  // namespace destillator
