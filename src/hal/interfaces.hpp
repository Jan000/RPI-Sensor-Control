#pragma once

#include <cstdint>
#include <map>
#include <span>
#include <stdexcept>
#include <vector>

#include "core/interface.hpp"
#include "core/types.hpp"

namespace destillator::hal {

/// Fehler beim Zugriff auf Hardware (Bus, GPIO, Treiber).
class HardwareError : public std::runtime_error {
public:
    using std::runtime_error::runtime_error;
};

/// Ein Sensor liefert keinen gültigen Messwert.
class SensorError : public HardwareError {
public:
    using HardwareError::HardwareError;
};

using Readings = std::map<Quantity, double>;

/// Ein physischer Sensor mit einer oder mehreren Messgrößen. Blockierend.
class SensorDevice : public Interface {
public:
    [[nodiscard]] virtual std::vector<Quantity> quantities() const = 0;
    /// Aktuelle Messwerte; wirft SensorError bei Fehlern.
    virtual Readings read() = 0;
};

/// Schaltausgang (Relais; später auch SSR im Ein/Aus-Betrieb).
class BinaryOutput : public Interface {
public:
    [[nodiscard]] virtual bool isOn() const = 0;
    virtual void set(bool on) = 0;
};

/// Ein Baustein an einem SPI-Bus (Vollduplex-Übertragung, CS wird intern geschaltet).
class SpiDevice : public Interface {
public:
    virtual std::vector<std::uint8_t> transfer(std::span<const std::uint8_t> data) = 0;
};

/// Register-Zugriff auf einen I2C-Bus.
class I2cBus : public Interface {
public:
    virtual std::vector<std::uint8_t> readBlock(std::uint8_t address, std::uint8_t reg,
                                                std::size_t length) = 0;
    virtual void writeByte(std::uint8_t address, std::uint8_t reg, std::uint8_t value) = 0;
};

}  // namespace destillator::hal
