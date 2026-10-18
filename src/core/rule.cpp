#include "core/rule.hpp"

#include <cmath>
#include <format>

namespace destillator {
namespace {

template <typename T>
T field(const nlohmann::json& j, const char* key, T fallback) {
    if (!j.contains(key) || j.at(key).is_null()) {
        return fallback;
    }
    try {
        return j.at(key).get<T>();
    } catch (const nlohmann::json::exception&) {
        throw RuleError(std::format("Feld '{}' hat falschen Datentyp", key));
    }
}

template <typename T>
T required(const nlohmann::json& j, const char* key) {
    if (!j.contains(key)) {
        throw RuleError(std::format("Feld '{}' fehlt", key));
    }
    return field<T>(j, key, T{});
}

}  // namespace

void to_json(nlohmann::json& j, const Rule& rule) {
    j = {
        {"id", rule.id},
        {"name", rule.name},
        {"enabled", rule.enabled},
        {"channel_id", rule.channelId},
        {"comparison", rule.comparison == Comparison::Above ? "above" : "below"},
        {"threshold", rule.threshold},
        {"hysteresis", rule.hysteresis},
        {"delay_s", rule.delayS},
        {"relay_actions", nlohmann::json::array()},
        {"notify", nullptr},
    };
    for (const auto& a : rule.relayActions) {
        j["relay_actions"].push_back(
            {{"relay_id", a.relayId}, {"on", a.on}, {"revert_on_clear", a.revertOnClear}});
    }
    if (rule.notify) {
        j["notify"] = {{"severity", toString(rule.notify->severity)},
                       {"notify_on_clear", rule.notify->notifyOnClear}};
    }
}

void from_json(const nlohmann::json& j, Rule& rule) {
    if (!j.is_object()) {
        throw RuleError("Regel muss ein JSON-Objekt sein");
    }
    rule.id = field<std::string>(j, "id", "");
    rule.name = required<std::string>(j, "name");
    rule.enabled = field(j, "enabled", true);
    rule.channelId = required<std::string>(j, "channel_id");
    const auto comparison = required<std::string>(j, "comparison");
    if (comparison == "above") {
        rule.comparison = Comparison::Above;
    } else if (comparison == "below") {
        rule.comparison = Comparison::Below;
    } else {
        throw RuleError("'comparison' muss 'above' oder 'below' sein");
    }
    rule.threshold = required<double>(j, "threshold");
    rule.hysteresis = field(j, "hysteresis", 0.5);
    rule.delayS = field(j, "delay_s", 0.0);

    if (rule.name.empty() || rule.name.size() > 80) {
        throw RuleError("'name' muss 1-80 Zeichen lang sein");
    }
    if (!std::isfinite(rule.threshold)) {
        throw RuleError("'threshold' ungültig");
    }
    if (!std::isfinite(rule.hysteresis) || rule.hysteresis < 0) {
        throw RuleError("'hysteresis' muss >= 0 sein");
    }
    if (!std::isfinite(rule.delayS) || rule.delayS < 0 || rule.delayS > 86400) {
        throw RuleError("'delay_s' muss zwischen 0 und 86400 liegen");
    }

    rule.relayActions.clear();
    if (j.contains("relay_actions") && !j.at("relay_actions").is_null()) {
        if (!j.at("relay_actions").is_array()) {
            throw RuleError("'relay_actions' muss eine Liste sein");
        }
        for (const auto& a : j.at("relay_actions")) {
            rule.relayActions.push_back({.relayId = required<std::string>(a, "relay_id"),
                                         .on = field(a, "on", true),
                                         .revertOnClear = field(a, "revert_on_clear", true)});
        }
    }
    rule.notify.reset();
    if (j.contains("notify") && !j.at("notify").is_null()) {
        const auto& n = j.at("notify");
        const auto severity = severityFromString(field<std::string>(n, "severity", "warning"));
        if (!severity) {
            throw RuleError("'notify.severity' muss info, warning oder critical sein");
        }
        rule.notify =
            NotifyAction{.severity = *severity, .notifyOnClear = field(n, "notify_on_clear", true)};
    }
    if (rule.relayActions.empty() && !rule.notify) {
        throw RuleError("Regel braucht mindestens eine Aktion (Relais oder Warnung)");
    }
}

}  // namespace destillator
