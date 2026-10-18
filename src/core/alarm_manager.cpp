#include "core/alarm_manager.hpp"

#include <spdlog/spdlog.h>

#include <format>

namespace destillator {

AlarmManager::AlarmManager(Executor& executor, EventBus& bus, AlarmLog& log, Notifier& notifier,
                           Duration renotifyCooldown)
    : executor_(executor),
      bus_(bus),
      log_(log),
      notifier_(notifier),
      cooldown_(renotifyCooldown),
      subscription_(bus.subscribe([this](const Event& e) {
          if (const auto* ch = std::get_if<ChannelEvent>(&e)) {
              onChannel(ch->state);
          }
      })) {
}

AlarmManager::~AlarmManager() {
    bus_.unsubscribe(subscription_);
}

void AlarmManager::raise(const std::string& key, const std::string& title,
                         const std::string& message, Severity severity, bool notify) {
    if (active_.contains(key)) {
        return;
    }
    Alarm alarm;
    alarm.key = key;
    alarm.message = message;
    alarm.severity = severity;
    alarm.raisedAt = std::chrono::system_clock::now();
    alarm.id = log_.insertAlarm(alarm);
    active_.emplace(key, alarm);
    spdlog::warn("Alarm [{}] {}: {}", toString(severity), title, message);
    bus_.publish(AlarmEvent{alarm});
    if (notify) {
        send(key, {.title = title, .message = message, .severity = severity});
    }
}

void AlarmManager::clear(const std::string& key, const std::string& message, bool notify) {
    const auto it = active_.find(key);
    if (it == active_.end()) {
        return;
    }
    Alarm alarm = it->second;
    active_.erase(it);
    alarm.clearedAt = std::chrono::system_clock::now();
    log_.updateAlarm(alarm);
    spdlog::info("Alarm aufgehoben: {}", message);
    bus_.publish(AlarmEvent{alarm});
    if (notify) {
        // Entwarnungen unterliegen nicht der Abkühlzeit.
        notifier_.notify({.title = "Entwarnung", .message = message, .severity = Severity::Info});
    }
}

bool AlarmManager::acknowledge(std::int64_t id) {
    for (auto& [key, alarm] : active_) {
        if (alarm.id == id) {
            if (!alarm.ackedAt) {
                alarm.ackedAt = std::chrono::system_clock::now();
                log_.updateAlarm(alarm);
                bus_.publish(AlarmEvent{alarm});
            }
            return true;
        }
    }
    return false;
}

std::vector<Alarm> AlarmManager::active() const {
    std::vector<Alarm> out;
    out.reserve(active_.size());
    for (const auto& [key, alarm] : active_) {
        out.push_back(alarm);
    }
    return out;
}

void AlarmManager::onChannel(const ChannelState& state) {
    const auto key = "fault:" + state.channel.id;
    if (state.status == ChannelStatus::Fault) {
        raise(key, "Sensorstörung", std::format("{}: {}", state.channel.name, state.error),
              Severity::Critical, true);
    } else if (state.status == ChannelStatus::Ok) {
        clear(key, std::format("{}: Sensor liefert wieder Messwerte", state.channel.name), true);
    }
}

void AlarmManager::send(const std::string& key, Notification notification) {
    const auto now = executor_.now();
    const auto last = lastNotified_.find(key);
    if (last != lastNotified_.end() && now - last->second < cooldown_) {
        spdlog::debug("Benachrichtigung für '{}' unterdrückt (Abkühlzeit)", key);
        return;
    }
    lastNotified_[key] = now;
    notifier_.notify(notification);
}

}  // namespace destillator
