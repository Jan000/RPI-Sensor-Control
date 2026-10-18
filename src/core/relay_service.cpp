#include "core/relay_service.hpp"

#include <spdlog/spdlog.h>

namespace destillator {

RelayService::RelayService(EventBus& bus, SettingsStore& settings, std::vector<RelayInfo> relays)
    : bus_(bus), settings_(settings) {
    const auto labels = settings_.labels(LabelKind::Relay);
    const auto modes = settings_.relayModes();
    for (auto& r : relays) {
        Entry entry;
        entry.state.id = r.id;
        const auto label = labels.find(r.id);
        entry.state.name = label != labels.end() ? label->second : r.name;
        const auto mode = modes.find(r.id);
        entry.state.mode = mode != modes.end() ? mode->second : RelayMode::Auto;
        entry.state.on = r.output->isOn();
        entry.state.lastSource = SwitchSource::Startup;
        entry.safeState = r.safeState;
        entry.output = std::move(r.output);
        order_.push_back(r.id);
        relays_.emplace(r.id, std::move(entry));
    }
}

RelayService::~RelayService() = default;

std::vector<RelayState> RelayService::relays() const {
    std::vector<RelayState> out;
    out.reserve(order_.size());
    for (const auto& id : order_) {
        out.push_back(relays_.at(id).state);
    }
    return out;
}

const RelayState* RelayService::relay(const std::string& id) const {
    const auto it = relays_.find(id);
    return it != relays_.end() ? &it->second.state : nullptr;
}

RelayService::Result RelayService::set(const std::string& id, bool on, SwitchSource source) {
    const auto it = relays_.find(id);
    if (it == relays_.end()) {
        return Result::UnknownRelay;
    }
    auto& entry = it->second;
    bool modeChanged = false;
    switch (source) {
        case SwitchSource::User:
            if (entry.state.mode != RelayMode::Manual) {
                entry.state.mode = RelayMode::Manual;
                settings_.setRelayMode(id, RelayMode::Manual);
                modeChanged = true;
            }
            break;
        case SwitchSource::Rule:
        case SwitchSource::Control:
        case SwitchSource::Safety:
            if (entry.state.mode != RelayMode::Auto) {
                return Result::Ignored;
            }
            break;
        case SwitchSource::Startup:
            break;
    }
    return apply(entry, on, source, modeChanged);
}

RelayService::Result RelayService::setMode(const std::string& id, RelayMode mode) {
    const auto it = relays_.find(id);
    if (it == relays_.end()) {
        return Result::UnknownRelay;
    }
    auto& state = it->second.state;
    if (state.mode != mode) {
        state.mode = mode;
        settings_.setRelayMode(id, mode);
        spdlog::info("Relais '{}' im Modus {}", id, toString(mode));
        bus_.publish(RelayEvent{state});
    }
    return Result::Ok;
}

bool RelayService::rename(const std::string& id, const std::string& name) {
    const auto it = relays_.find(id);
    if (it == relays_.end()) {
        return false;
    }
    it->second.state.name = name;
    settings_.setLabel(LabelKind::Relay, id, name);
    bus_.publish(RelayEvent{it->second.state});
    return true;
}

RelayService::Result RelayService::toSafeState(const std::string& id) {
    const auto it = relays_.find(id);
    if (it == relays_.end()) {
        return Result::UnknownRelay;
    }
    return set(id, it->second.safeState, SwitchSource::Safety);
}

void RelayService::allToSafeState() {
    for (auto& [id, entry] : relays_) {
        apply(entry, entry.safeState, SwitchSource::Safety, false);
    }
}

RelayService::Result RelayService::apply(Entry& entry, bool on, SwitchSource source,
                                         bool forcePublish) {
    // Auch bei unverändertem Zustand schreiben: stellt sicher, dass Hardware und Modell
    // übereinstimmen; ein Event gibt es aber nur bei einer Änderung.
    try {
        entry.output->set(on);
    } catch (const hal::HardwareError& e) {
        spdlog::error("Relais '{}' konnte nicht geschaltet werden: {}", entry.state.id, e.what());
        return Result::HardwareError;
    }
    if (entry.state.on == on) {
        if (forcePublish) {
            bus_.publish(RelayEvent{entry.state});
        }
        return Result::Ok;
    }
    entry.state.on = on;
    entry.state.lastSource = source;
    entry.state.changedAt = std::chrono::system_clock::now();
    spdlog::info("Relais '{}' {} ({})", entry.state.id, on ? "EIN" : "AUS", toString(source));
    bus_.publish(RelayEvent{entry.state});
    return Result::Ok;
}

}  // namespace destillator
