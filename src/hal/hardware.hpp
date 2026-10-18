#pragma once

#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "core/config.hpp"
#include "hal/interfaces.hpp"

namespace destillator::hal {

namespace linux_hw {
class SpiBus;
}

class Hardware;

/// Erzeugt einen Sensor aus den Treiber-Optionen der Konfiguration.
using SensorFactory = std::function<std::unique_ptr<SensorDevice>(Hardware&, const toml::table&)>;

struct DriverSpec {
    std::vector<Quantity> quantities;
    SensorFactory create;
};

/// Treiber-Registry. Neue Sensortypen: Treiber implementieren und hier eintragen –
/// der Rest der Anwendung arbeitet nur mit SensorDevice.
const std::map<std::string, DriverSpec, std::less<>>& sensorDrivers();
const DriverSpec& driverSpec(std::string_view name);

/// Besitzt die gemeinsam genutzten Busse und baut Geräte aus der Konfiguration.
class Hardware {
public:
    explicit Hardware(HalConfig config);
    ~Hardware();
    Hardware(const Hardware&) = delete;
    Hardware& operator=(const Hardware&) = delete;
    Hardware(Hardware&&) = delete;
    Hardware& operator=(Hardware&&) = delete;

    [[nodiscard]] bool mock() const { return config_.backend == HalConfig::Backend::Mock; }
    [[nodiscard]] const HalConfig& config() const { return config_; }

    std::unique_ptr<SensorDevice> createSensor(const SensorConfig& cfg);
    std::unique_ptr<BinaryOutput> createRelay(const RelayConfig& cfg);

    // Für Treiber-Fabriken (lazy geöffnet):
    std::unique_ptr<SpiDevice> spiDevice(unsigned csPin);
    I2cBus& i2c();

private:
    HalConfig config_;
    std::shared_ptr<linux_hw::SpiBus> spi_;
    std::unique_ptr<I2cBus> i2c_;
};

}  // namespace destillator::hal
