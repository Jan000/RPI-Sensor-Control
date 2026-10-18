#pragma once

#include <map>
#include <string>
#include <vector>

#include "core/ports.hpp"

namespace destillator::testing {

class FakeSettings final : public SettingsStore {
public:
    [[nodiscard]] std::map<std::string, std::string> labels(LabelKind kind) const override {
        const auto it = labels_.find(kind);
        return it != labels_.end() ? it->second : std::map<std::string, std::string>{};
    }
    void setLabel(LabelKind kind, const std::string& id, const std::string& name) override {
        labels_[kind][id] = name;
    }
    [[nodiscard]] std::map<std::string, RelayMode> relayModes() const override { return modes; }
    void setRelayMode(const std::string& id, RelayMode mode) override { modes[id] = mode; }

    std::map<std::string, RelayMode> modes;

private:
    std::map<LabelKind, std::map<std::string, std::string>> labels_;
};

class FakeRuleStore final : public RuleStore {
public:
    [[nodiscard]] std::vector<Rule> loadRules() const override {
        std::vector<Rule> out;
        for (const auto& [id, r] : rules) {
            out.push_back(r);
        }
        return out;
    }
    void saveRule(const Rule& rule) override { rules[rule.id] = rule; }
    void deleteRule(const std::string& id) override { rules.erase(id); }

    std::map<std::string, Rule> rules;
};

class FakeAlarmLog final : public AlarmLog {
public:
    std::int64_t insertAlarm(const Alarm& alarm) override {
        alarms.push_back(alarm);
        alarms.back().id = static_cast<std::int64_t>(alarms.size());
        return alarms.back().id;
    }
    void updateAlarm(const Alarm& alarm) override {
        alarms.at(static_cast<std::size_t>(alarm.id - 1)) = alarm;
    }
    [[nodiscard]] std::vector<Alarm> recentAlarms(int /*limit*/) const override { return alarms; }

    std::vector<Alarm> alarms;
};

class FakeNotifier final : public Notifier {
public:
    void notify(const Notification& n) override { sent.push_back(n); }

    std::vector<Notification> sent;
};

}  // namespace destillator::testing
