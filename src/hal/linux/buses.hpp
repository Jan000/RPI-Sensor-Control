#pragma once

#include <memory>
#include <mutex>
#include <string>

#include "hal/interfaces.hpp"

namespace destillator::hal::linux_hw {

/// SPI-Controller (spidev), an dem mehrere Bausteine mit eigenem GPIO-Chip-Select hängen.
/// Der Kernel schaltet kein CS (``dtoverlay=spi0-0cs``); jede Übertragung sperrt den Bus.
class SpiBus : public std::enable_shared_from_this<SpiBus> {
public:
    SpiBus(const std::string& device, unsigned speedHz, std::string gpioChip);
    ~SpiBus();
    SpiBus(const SpiBus&) = delete;
    SpiBus& operator=(const SpiBus&) = delete;
    SpiBus(SpiBus&&) = delete;
    SpiBus& operator=(SpiBus&&) = delete;

    /// Baustein mit Chip-Select an ``csPin`` (aktiv LOW).
    std::unique_ptr<SpiDevice> device(unsigned csPin);

    std::vector<std::uint8_t> transfer(BinaryOutput& cs, std::span<const std::uint8_t> data);

private:
    int fd_ = -1;
    unsigned speedHz_;
    std::string gpioChip_;
    std::mutex mutex_;
};

/// I2C-Bus über /dev/i2c-N (kombinierte Schreib-/Lese-Transaktionen).
class LinuxI2cBus final : public I2cBus {
public:
    explicit LinuxI2cBus(const std::string& device);
    ~LinuxI2cBus() override;

    std::vector<std::uint8_t> readBlock(std::uint8_t address, std::uint8_t reg,
                                        std::size_t length) override;
    void writeByte(std::uint8_t address, std::uint8_t reg, std::uint8_t value) override;

private:
    int fd_ = -1;
    std::string device_;
    std::mutex mutex_;
};

}  // namespace destillator::hal::linux_hw
