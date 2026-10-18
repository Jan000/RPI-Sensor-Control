#pragma once

#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <variant>

#include "core/types.hpp"

namespace destillator {

struct Alarm {
    std::int64_t id = 0;
    std::string key;  ///< z.B. "rule:<id>" oder "fault:<channel>"
    std::string message;
    Severity severity = Severity::Warning;
    SystemTime raisedAt;
    std::optional<SystemTime> clearedAt;
    std::optional<SystemTime> ackedAt;

    [[nodiscard]] bool active() const { return !clearedAt.has_value(); }
};

struct ChannelEvent {
    ChannelState state;
};
struct RelayEvent {
    RelayState state;
};
struct AlarmEvent {
    Alarm alarm;
};
struct RuleStateEvent {
    std::string ruleId;
    std::string state;
};

using Event = std::variant<ChannelEvent, RelayEvent, AlarmEvent, RuleStateEvent>;

/// Synchrone Verteilung von Ereignissen auf dem Core-Executor-Thread.
class EventBus {
public:
    using Handler = std::function<void(const Event&)>;
    using SubscriptionId = std::uint64_t;

    SubscriptionId subscribe(Handler handler) {
        const auto id = nextId_++;
        handlers_.emplace(id, std::move(handler));
        return id;
    }

    void unsubscribe(SubscriptionId id) { handlers_.erase(id); }

    void publish(const Event& event) const {
        // Kopie: Handler dürfen sich während der Zustellung ab-/anmelden.
        const auto handlers = handlers_;
        for (const auto& [id, handler] : handlers) {
            handler(event);
        }
    }

private:
    std::map<SubscriptionId, Handler> handlers_;
    SubscriptionId nextId_ = 1;
};

}  // namespace destillator
