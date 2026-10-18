#include "hal/linux/buses.hpp"

#include <fcntl.h>
#include <linux/i2c-dev.h>
#include <linux/i2c.h>
#include <linux/spi/spidev.h>
#include <sys/ioctl.h>
#include <unistd.h>

#include <array>
#include <cerrno>
#include <cstring>
#include <format>

#include "hal/linux/gpio.hpp"

namespace destillator::hal::linux_hw {
namespace {

constexpr std::uint8_t kSpiMode = SPI_MODE_1;  // MAX31865 unterstützt Modus 1 und 3
constexpr std::uint8_t kBitsPerWord = 8;

std::string errnoText() { return std::strerror(errno); }

class GpioCsSpiDevice final : public SpiDevice {
public:
    GpioCsSpiDevice(std::shared_ptr<SpiBus> bus, std::unique_ptr<BinaryOutput> cs)
        : bus_(std::move(bus)), cs_(std::move(cs)) {}

    std::vector<std::uint8_t> transfer(std::span<const std::uint8_t> data) override {
        return bus_->transfer(*cs_, data);
    }

private:
    std::shared_ptr<SpiBus> bus_;
    std::unique_ptr<BinaryOutput> cs_;
};

}  // namespace

SpiBus::SpiBus(const std::string& device, unsigned speedHz, std::string gpioChip)
    : speedHz_(speedHz), gpioChip_(std::move(gpioChip)) {
    fd_ = ::open(device.c_str(), O_RDWR | O_CLOEXEC);
    if (fd_ < 0) {
        throw HardwareError(std::format("{} nicht verfügbar ({}) – SPI aktiviert?", device,
                                        errnoText()));
    }
    std::uint8_t mode = kSpiMode;
    std::uint8_t bits = kBitsPerWord;
    // NOLINTBEGIN(cppcoreguidelines-pro-type-vararg): ioctl ist variadisch
    if (::ioctl(fd_, SPI_IOC_WR_MODE, &mode) < 0 ||
        ::ioctl(fd_, SPI_IOC_WR_BITS_PER_WORD, &bits) < 0 ||
        ::ioctl(fd_, SPI_IOC_WR_MAX_SPEED_HZ, &speedHz_) < 0) {
        const auto err = errnoText();
        ::close(fd_);
        throw HardwareError(std::format("{}: Konfiguration fehlgeschlagen ({})", device, err));
    }
    // NOLINTEND(cppcoreguidelines-pro-type-vararg)
}

SpiBus::~SpiBus() {
    if (fd_ >= 0) {
        ::close(fd_);
    }
}

std::unique_ptr<SpiDevice> SpiBus::device(unsigned csPin) {
    // CS: aktiv LOW, Ruhezustand HIGH (logisch "aus").
    auto cs = std::make_unique<GpioOutput>(gpioChip_, csPin, /*activeHigh=*/false,
                                           /*initial=*/false);
    return std::make_unique<GpioCsSpiDevice>(shared_from_this(), std::move(cs));
}

std::vector<std::uint8_t> SpiBus::transfer(BinaryOutput& cs, std::span<const std::uint8_t> data) {
    std::vector<std::uint8_t> rx(data.size());
    spi_ioc_transfer tr{};
    tr.tx_buf = reinterpret_cast<std::uintptr_t>(data.data());  // NOLINT: Kernel-ABI
    tr.rx_buf = reinterpret_cast<std::uintptr_t>(rx.data());    // NOLINT: Kernel-ABI
    tr.len = static_cast<std::uint32_t>(data.size());
    tr.speed_hz = speedHz_;
    tr.bits_per_word = kBitsPerWord;

    const std::lock_guard lock{mutex_};
    cs.set(true);
    const int rc = ::ioctl(fd_, SPI_IOC_MESSAGE(1), &tr);  // NOLINT: ioctl ist variadisch
    const auto err = errno;
    cs.set(false);
    if (rc < 0) {
        throw HardwareError(std::format("SPI-Übertragung fehlgeschlagen: {}", std::strerror(err)));
    }
    return rx;
}

LinuxI2cBus::LinuxI2cBus(const std::string& device) : device_(device) {
    fd_ = ::open(device.c_str(), O_RDWR | O_CLOEXEC);
    if (fd_ < 0) {
        throw HardwareError(std::format("{} nicht verfügbar ({}) – I2C aktiviert?", device,
                                        errnoText()));
    }
}

LinuxI2cBus::~LinuxI2cBus() {
    if (fd_ >= 0) {
        ::close(fd_);
    }
}

std::vector<std::uint8_t> LinuxI2cBus::readBlock(std::uint8_t address, std::uint8_t reg,
                                                 std::size_t length) {
    std::vector<std::uint8_t> rx(length);
    std::array<i2c_msg, 2> msgs{};
    msgs[0] = {.addr = address, .flags = 0, .len = 1, .buf = &reg};
    msgs[1] = {.addr = address,
               .flags = I2C_M_RD,
               .len = static_cast<std::uint16_t>(length),
               .buf = rx.data()};
    i2c_rdwr_ioctl_data xfer{.msgs = msgs.data(), .nmsgs = msgs.size()};

    const std::lock_guard lock{mutex_};
    if (::ioctl(fd_, I2C_RDWR, &xfer) < 0) {  // NOLINT: ioctl ist variadisch
        throw HardwareError(std::format("{}: Lesen von 0x{:02X}/0x{:02X} fehlgeschlagen ({})",
                                        device_, address, reg, errnoText()));
    }
    return rx;
}

void LinuxI2cBus::writeByte(std::uint8_t address, std::uint8_t reg, std::uint8_t value) {
    std::array<std::uint8_t, 2> buf{reg, value};
    i2c_msg msg{.addr = address, .flags = 0, .len = buf.size(), .buf = buf.data()};
    i2c_rdwr_ioctl_data xfer{.msgs = &msg, .nmsgs = 1};

    const std::lock_guard lock{mutex_};
    if (::ioctl(fd_, I2C_RDWR, &xfer) < 0) {  // NOLINT: ioctl ist variadisch
        throw HardwareError(std::format("{}: Schreiben an 0x{:02X}/0x{:02X} fehlgeschlagen ({})",
                                        device_, address, reg, errnoText()));
    }
}

}  // namespace destillator::hal::linux_hw
