#pragma once

#include <map>
#include <string>
#include <vector>

#include "core/events.hpp"
#include "core/interface.hpp"
#include "core/rule.hpp"
#include "core/types.hpp"

/// Schnittstellen, über die der Core mit Persistenz und Benachrichtigung spricht.
/// Implementierungen liegen in storage/ bzw. notify/; Tests verwenden einfache Fakes.
namespace destillator {

enum class LabelKind { Channel, Relay };

/// Vom Nutzer änderbare Einstellungen (Anzeigenamen, Relais-Modi).
class SettingsStore : public Interface {
public:
    [[nodiscard]] virtual std::map<std::string, std::string> labels(LabelKind kind) const = 0;
    virtual void setLabel(LabelKind kind, const std::string& id, const std::string& name) = 0;
    [[nodiscard]] virtual std::map<std::string, RelayMode> relayModes() const = 0;
    virtual void setRelayMode(const std::string& id, RelayMode mode) = 0;
};

class RuleStore : public Interface {
public:
    [[nodiscard]] virtual std::vector<Rule> loadRules() const = 0;
    virtual void saveRule(const Rule& rule) = 0;
    virtual void deleteRule(const std::string& id) = 0;
};

class AlarmLog : public Interface {
public:
    /// Speichert einen neuen Alarm und liefert dessen ID.
    virtual std::int64_t insertAlarm(const Alarm& alarm) = 0;
    virtual void updateAlarm(const Alarm& alarm) = 0;
    [[nodiscard]] virtual std::vector<Alarm> recentAlarms(int limit) const = 0;
};

struct Notification {
    std::string title;
    std::string message;
    Severity severity = Severity::Warning;
};

/// Versendet Benachrichtigungen asynchron (darf den Aufrufer nicht blockieren).
class Notifier : public Interface {
public:
    virtual void notify(const Notification& notification) = 0;
};

}  // namespace destillator
