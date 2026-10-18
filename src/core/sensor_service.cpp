#include "core/sensor_service.hpp"

#include <spdlog/spdlog.h>

#include <format>

namespace destillator {
namespace {

std::string defaultName(const SensorService::SensorInfo& s, Quantity q) {
    if (s.quantities.size() == 1) {
        return s.name;
    }
    return std::format("{} ({})", s.name, q == Quantity::Temperature ? "Temperatur" : "Druck");
}

}  // namespace

SensorService::SensorService(EventBus& bus, SettingsStore& settings,
                             const std::vector<SensorInfo>& sensors)
    : bus_(bus), settings_(settings) {
    const auto labels = settings_.labels(LabelKind::Channel);
    for (const auto& info : sensors) {
        sensors_.emplace(info.id, Sensor{info});
        for (const auto q : info.quantities) {
            const auto id = channelId(info.id, q);
            const auto label = labels.find(id);
            ChannelState state;
            state.channel =
                Channel{.id = id,
                        .sensorId = info.id,
                        .name = label != labels.end() ? label->second : defaultName(info, q),
                        .quantity = q};
            channels_.emplace(id, std::move(state));
            order_.push_back(id);
        }
    }
}

std::string SensorService::channelId(std::string_view sensorId, Quantity q) {
    return std::format("{}.{}", sensorId, toString(q));
}

std::vector<ChannelState> SensorService::channels() const {
    std::vector<ChannelState> out;
    out.reserve(order_.size());
    for (const auto& id : order_) {
        out.push_back(channels_.at(id));
    }
    return out;
}

const ChannelState* SensorService::channel(const std::string& id) const {
    const auto it = channels_.find(id);
    return it != channels_.end() ? &it->second : nullptr;
}

void SensorService::onReading(const std::string& sensorId, const SensorValues& values,
                              SystemTime at, SteadyTime steadyNow) {
    const auto it = sensors_.find(sensorId);
    if (it == sensors_.end()) {
        return;
    }
    auto& sensor = it->second;
    for (const auto& [q, value] : values) {
        if (!isPlausible(q, value)) {
            onError(sensorId, std::format("Unplausibler Messwert {:.2f} {}", value, unitOf(q)), at);
            return;
        }
    }
    if (sensor.consecutiveErrors >= sensor.info.faultAfter) {
        spdlog::info("Sensor '{}' liefert wieder gültige Werte", sensorId);
    }
    sensor.consecutiveErrors = 0;
    lastSuccess_ = steadyNow;
    for (const auto& [q, value] : values) {
        auto ch = channels_.find(channelId(sensorId, q));
        if (ch == channels_.end()) {
            continue;
        }
        auto& state = ch->second;
        state.status = ChannelStatus::Ok;
        state.value = value;
        state.updatedAt = at;
        state.error.clear();
        bus_.publish(ChannelEvent{state});
    }
}

void SensorService::onError(const std::string& sensorId, const std::string& error, SystemTime at) {
    const auto it = sensors_.find(sensorId);
    if (it == sensors_.end()) {
        return;
    }
    auto& sensor = it->second;
    ++sensor.consecutiveErrors;
    spdlog::debug("Sensor '{}' Lesefehler {}/{}: {}", sensorId, sensor.consecutiveErrors,
                  sensor.info.faultAfter, error);
    if (sensor.consecutiveErrors >= sensor.info.faultAfter) {
        setFault(sensor, error, at);
    }
}

void SensorService::setFault(Sensor& sensor, const std::string& error, SystemTime at) {
    for (const auto q : sensor.info.quantities) {
        auto& state = channels_.at(channelId(sensor.info.id, q));
        const bool changed = state.status != ChannelStatus::Fault || state.error != error;
        if (!changed) {
            continue;
        }
        if (state.status != ChannelStatus::Fault) {
            spdlog::warn("Kanal '{}' gestört: {}", state.channel.id, error);
        }
        state.status = ChannelStatus::Fault;
        state.value.reset();
        state.updatedAt = at;
        state.error = error;
        bus_.publish(ChannelEvent{state});
    }
}

bool SensorService::rename(const std::string& channelId, const std::string& name) {
    const auto it = channels_.find(channelId);
    if (it == channels_.end()) {
        return false;
    }
    it->second.channel.name = name;
    settings_.setLabel(LabelKind::Channel, channelId, name);
    bus_.publish(ChannelEvent{it->second});
    return true;
}

}  // namespace destillator
