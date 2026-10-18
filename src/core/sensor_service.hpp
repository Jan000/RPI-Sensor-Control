#pragma once

#include <map>
#include <optional>
#include <string>
#include <vector>

#include "core/config.hpp"
#include "core/events.hpp"
#include "core/ports.hpp"
#include "core/types.hpp"

namespace destillator {

/// Messwerte aus Rohdaten eines Sensors (Größe → Wert).
using SensorValues = std::map<Quantity, double>;

/// Verwaltet den aktuellen Zustand aller Messkanäle. Läuft auf dem Core-Executor.
class SensorService {
public:
    struct SensorInfo {
        std::string id;
        std::string name;
        std::vector<Quantity> quantities;
        int faultAfter = 3;
    };

    SensorService(EventBus& bus, SettingsStore& settings, const std::vector<SensorInfo>& sensors);

    static std::string channelId(std::string_view sensorId, Quantity q);

    [[nodiscard]] std::vector<ChannelState> channels() const;
    [[nodiscard]] const ChannelState* channel(const std::string& id) const;
    [[nodiscard]] std::optional<SteadyTime> lastSuccess() const { return lastSuccess_; }

    void onReading(const std::string& sensorId, const SensorValues& values, SystemTime at,
                   SteadyTime steadyNow);
    void onError(const std::string& sensorId, const std::string& error, SystemTime at);
    /// Anzeigenamen ändern; false, wenn der Kanal unbekannt ist.
    bool rename(const std::string& channelId, const std::string& name);

private:
    struct Sensor {
        SensorInfo info;
        int consecutiveErrors = 0;
    };

    void setFault(Sensor& sensor, const std::string& error, SystemTime at);

    EventBus& bus_;
    SettingsStore& settings_;
    std::map<std::string, Sensor> sensors_;
    std::map<std::string, ChannelState> channels_;  // sortiert nach Kanal-ID
    std::vector<std::string> order_;                // Reihenfolge wie in der Konfiguration
    std::optional<SteadyTime> lastSuccess_;
};

}  // namespace destillator
