#include "hal/hardware.hpp"

#include <format>
#include <functional>

#include "hal/bmp280.hpp"
#include "hal/linux/buses.hpp"
#include "hal/linux/gpio.hpp"
#include "hal/max31865.hpp"
#include "hal/mock.hpp"

namespace destillator::hal {
namespace {

template <typename T>
T option(const toml::table& t, std::string_view key, T fallback) {
    if (const auto* node = t.get(key)) {
        if (auto v = node->value<T>()) {
            return *v;
        }
        throw HardwareError(std::format("Option '{}' hat falschen Datentyp", key));
    }
    return fallback;
}

void rejectUnknown(const toml::table& t, std::initializer_list<std::string_view> known) {
    for (const auto& [key, _] : t) {
        if (std::ranges::find(known, key.str()) == known.end()) {
            throw HardwareError(std::format("Unbekannte Option '{}'", key.str()));
        }
    }
}

std::unique_ptr<SensorDevice> createMax31865(Hardware& hw, const toml::table& t) {
    rejectUnknown(t, {"cs_pin", "wires", "r_ref", "r_nominal", "filter_hz"});
    const auto csPin = option<int64_t>(t, "cs_pin", -1);
    if (csPin < 0 || csPin > 27) {
        throw HardwareError("Option 'cs_pin' (0-27) fehlt oder ist ungültig");
    }
    Max31865::Options o;
    o.csPin = static_cast<unsigned>(csPin);
    o.wires = static_cast<int>(option<int64_t>(t, "wires", o.wires));
    o.rRef = option(t, "r_ref", o.rRef);
    o.rNominal = option(t, "r_nominal", o.rNominal);
    o.filterHz = static_cast<int>(option<int64_t>(t, "filter_hz", o.filterHz));
    return std::make_unique<Max31865>(hw.spiDevice(o.csPin), o);
}

std::unique_ptr<SensorDevice> createBmp280(Hardware& hw, const toml::table& t) {
    rejectUnknown(t, {"address"});
    const auto address = option<int64_t>(t, "address", 0x76);
    if (address != 0x76 && address != 0x77) {
        throw HardwareError("Option 'address' muss 0x76 oder 0x77 sein");
    }
    return std::make_unique<Bmp280>(hw.i2c(), static_cast<std::uint8_t>(address));
}

}  // namespace

const std::map<std::string, DriverSpec, std::less<>>& sensorDrivers() {
    static const std::map<std::string, DriverSpec, std::less<>> kDrivers{
        {"max31865", {{Quantity::Temperature}, createMax31865}},
        {"bmp280", {{Quantity::Temperature, Quantity::Pressure}, createBmp280}},
    };
    return kDrivers;
}

const DriverSpec& driverSpec(std::string_view name) {
    const auto& drivers = sensorDrivers();
    if (auto it = drivers.find(name); it != drivers.end()) {
        return it->second;
    }
    std::string known;
    for (const auto& [n, _] : drivers) {
        known += (known.empty() ? "" : ", ") + n;
    }
    throw HardwareError(std::format("Unbekannter Sensortreiber '{}' (bekannt: {})", name, known));
}

Hardware::Hardware(HalConfig config) : config_(std::move(config)) {}

Hardware::~Hardware() = default;

std::unique_ptr<SensorDevice> Hardware::createSensor(const SensorConfig& cfg) {
    const auto& spec = driverSpec(cfg.driver);
    if (mock()) {
        return std::make_unique<MockSensor>(spec.quantities,
                                            static_cast<std::uint32_t>(std::hash<std::string>{}(cfg.id)));
    }
    try {
        return spec.create(*this, cfg.options);
    } catch (const SensorError&) {
        throw;
    } catch (const HardwareError& e) {
        throw HardwareError(std::format("Sensor '{}': {}", cfg.id, e.what()));
    }
}

std::unique_ptr<BinaryOutput> Hardware::createRelay(const RelayConfig& cfg) {
    if (mock()) {
        return std::make_unique<MockOutput>(cfg.safeState);
    }
    return std::make_unique<linux_hw::GpioOutput>(config_.gpioChip, cfg.pin, cfg.activeHigh,
                                                  cfg.safeState);
}

std::unique_ptr<SpiDevice> Hardware::spiDevice(unsigned csPin) {
    if (!spi_) {
        spi_ = std::make_shared<linux_hw::SpiBus>(config_.spiDevice, config_.spiSpeedHz,
                                                  config_.gpioChip);
    }
    return spi_->device(csPin);
}

I2cBus& Hardware::i2c() {
    if (!i2c_) {
        i2c_ = std::make_unique<linux_hw::LinuxI2cBus>(config_.i2cDevice);
    }
    return *i2c_;
}

}  // namespace destillator::hal
