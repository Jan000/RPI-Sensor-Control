#pragma once

#include <nlohmann/json.hpp>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

#include "core/types.hpp"

namespace destillator {

/// Ungültige Regeldefinition (wird als HTTP 400 an Client gemeldet).
class RuleError : public std::invalid_argument {
public:
    using std::invalid_argument::invalid_argument;
};

enum class Comparison : std::uint8_t { Above, Below };

/// Relais schalten, solange die Regel aktiv ist.
struct RelayAction {
    std::string relayId;
    bool on = true;
    bool revertOnClear = true;  ///< beim Aufheben in den Gegenzustand schalten
};

/// Warnung (Alarm + Push) auslösen.
struct NotifyAction {
    Severity severity = Severity::Warning;
    bool notifyOnClear = true;
};

/// Schwellwert-Regel: "Wenn <Kanal> <über/unter> <Schwelle> für <Verzögerung>, dann …".
/// Aufgehoben wird sie erst, wenn der Wert die Schwelle um die Hysterese zurück kreuzt.
struct Rule {
    std::string id;
    std::string name;
    bool enabled = true;
    std::string channelId;
    Comparison comparison = Comparison::Above;
    double threshold = 0.0;
    double hysteresis = 0.5;
    double delayS = 0.0;
    std::vector<RelayAction> relayActions;
    std::optional<NotifyAction> notify;

    [[nodiscard]] bool conditionMet(double value) const {
        return comparison == Comparison::Above ? value > threshold : value < threshold;
    }
    [[nodiscard]] bool clearConditionMet(double value) const {
        return comparison == Comparison::Above ? value < threshold - hysteresis
                                               : value > threshold + hysteresis;
    }
};

void to_json(nlohmann::json& j, const Rule& rule);
/// Wirft RuleError bei fehlenden/ungültigen Feldern.
void from_json(const nlohmann::json& j, Rule& rule);

}  // namespace destillator
