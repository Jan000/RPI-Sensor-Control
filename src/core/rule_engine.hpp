#pragma once

#include <map>
#include <optional>
#include <string>
#include <vector>

#include "core/alarm_manager.hpp"
#include "core/events.hpp"
#include "core/executor.hpp"
#include "core/ports.hpp"
#include "core/relay_service.hpp"
#include "core/rule.hpp"
#include "core/sensor_service.hpp"

namespace destillator {

enum class RuleState : std::uint8_t { Disabled, Inactive, Pending, Active, Fault };
std::string_view toString(RuleState s);

struct RuleView {
    Rule rule;
    RuleState state;
};

/// Wertet Schwellwert-Regeln bei jedem neuen Messwert aus. Läuft auf dem Core-Executor.
///
/// Ablauf je Regel: Bedingung erfüllt → (nach ``delay_s``) aktiv → Aktionen ausführen.
/// Aufheben erst, wenn der Wert die Schwelle um die Hysterese zurück kreuzt.
/// Bei Sensorstörung gehen die Relais der Regel in ihren sicheren Zustand.
class RuleEngine {
public:
    RuleEngine(Executor& executor, EventBus& bus, SensorService& sensors, RelayService& relays,
               AlarmManager& alarms, RuleStore& store);
    ~RuleEngine();
    RuleEngine(const RuleEngine&) = delete;
    RuleEngine& operator=(const RuleEngine&) = delete;
    RuleEngine(RuleEngine&&) = delete;
    RuleEngine& operator=(RuleEngine&&) = delete;

    [[nodiscard]] std::vector<RuleView> rules() const;
    [[nodiscard]] std::optional<RuleView> rule(const std::string& id) const;

    /// Legt eine Regel an (leere ID) oder ersetzt sie. Wirft RuleError bei ungültigen Bezügen.
    RuleView upsert(Rule rule);
    bool remove(const std::string& id);

private:
    struct Entry {
        Rule rule;
        bool active = false;
        bool fault = false;
        std::optional<SteadyTime> pendingSince;

        [[nodiscard]] RuleState state() const;
    };

    void validate(const Rule& rule) const;
    void onChannel(const ChannelState& state);
    void onRelay(const RelayState& state);
    void evaluate(Entry& entry, double value);
    void activate(Entry& entry, double value);
    void deactivate(Entry& entry, const std::string& reason);
    void applyRelayActions(const Entry& entry, bool active);
    void publishState(const Entry& entry);
    [[nodiscard]] std::string describe(const Rule& rule, double value) const;

    Executor& executor_;
    EventBus& bus_;
    SensorService& sensors_;
    RelayService& relays_;
    AlarmManager& alarms_;
    RuleStore& store_;
    EventBus::SubscriptionId subscription_;
    std::map<std::string, Entry> entries_;
    std::map<std::string, RelayMode> relayModes_;
};

}  // namespace destillator
