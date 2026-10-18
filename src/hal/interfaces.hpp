#pragma once

#include <cstdint>
#include <map>
#include <span>
#include <stdexcept>
#include <vector>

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
class SensorDevice {
public:
    SensorDevice() = default;
    SensorDevice(const SensorDevice&) = delete;
    SensorDevice& operator=(const SensorDevice&) = delete;
    SensorDevice(SensorDevice&&) = delete;
    SensorDevice& operator=(SensorDevice&&) = delete;
    virtual ~SensorDevice() = default;

    [[nodiscard]] virtual std::vector<Quantity> quantities() const = 0;
    /// Aktuelle Messwerte; wirft SensorError bei Fehlern.
    virtual Readings read() = 0;
};

/// Schaltausgang (Relais; später auch SSR im Ein/Aus-Betrieb).
class BinaryOutput {
public:
    BinaryOutput() = default;
    BinaryOutput(const BinaryOutput&) = delete;
    BinaryOutput& operator=(const BinaryOutput&) = delete;
    BinaryOutput(BinaryOutput&&) = delete;
    BinaryOutput& operator=(BinaryOutput&&) = delete;
    virtual ~BinaryOutput() = default;

    [[nodiscard]] virtual bool isOn() const = 0;
    virtual void set(bool on) = 0;
};

/// Ein Baustein an einem SPI-Bus (Vollduplex-Übertragung, CS wird intern geschaltet).
class SpiDevice {
public:
    SpiDevice() = default;
    SpiDevice(const SpiDevice&) = delete;
    SpiDevice& operator=(const SpiDevice&) = delete;
    SpiDevice(SpiDevice&&) = delete;
    SpiDevice& operator=(SpiDevice&&) = delete;
    virtual ~SpiDevice() = default;

    virtual std::vector<std::uint8_t> transfer(std::span<const std::uint8_t> data) = 0;
};

/// Register-Zugriff auf einen I2C-Bus.
class I2cBus {
public:
    I2cBus() = default;
    I2cBus(const I2cBus&) = delete;
    I2cBus& operator=(const I2cBus&) = delete;
    I2cBus(I2cBus&&) = delete;
    I2cBus& operator=(I2cBus&&) = delete;
    virtual ~I2cBus() = default;

    virtual std::vector<std::uint8_t> readBlock(std::uint8_t address, std::uint8_t reg,
                                                std::size_t length) = 0;
    virtual void writeByte(std::uint8_t address, std::uint8_t reg, std::uint8_t value) = 0;
};

}  // namespace destillator::hal
