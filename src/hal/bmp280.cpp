#include "hal/bmp280.hpp"

#include <format>

namespace destillator::hal {
namespace {

constexpr std::uint8_t kRegCalib = 0x88;
constexpr std::uint8_t kRegChipId = 0xD0;
constexpr std::uint8_t kRegCtrlMeas = 0xF4;
constexpr std::uint8_t kRegConfig = 0xF5;
constexpr std::uint8_t kRegData = 0xF7;
constexpr std::uint8_t kChipId = 0x58;

// Normalmodus, Temperatur x2, Druck x16 Oversampling
constexpr std::uint8_t kCtrlMeas = (0b010U << 5U) | (0b101U << 2U) | 0b11U;
// Standby 1000 ms, IIR-Filter x16
constexpr std::uint8_t kConfig = (0b101U << 5U) | (0b100U << 2U);

std::uint16_t u16(const std::vector<std::uint8_t>& d, std::size_t i) {
    return static_cast<std::uint16_t>(d.at(i) | (d.at(i + 1) << 8U));
}
std::int16_t s16(const std::vector<std::uint8_t>& d, std::size_t i) {
    return static_cast<std::int16_t>(u16(d, i));
}

}  // namespace

Bmp280::Calibration Bmp280::Calibration::fromBytes(const std::vector<std::uint8_t>& d) {
    return {u16(d, 0),  s16(d, 2),  s16(d, 4),  u16(d, 6),  s16(d, 8),  s16(d, 10),
            s16(d, 12), s16(d, 14), s16(d, 16), s16(d, 18), s16(d, 20), s16(d, 22)};
}

std::pair<double, double> Bmp280::compensate(std::int32_t adcT, std::int32_t adcP,
                                             const Calibration& cal) {
    double var1 = (adcT / 16384.0 - cal.t1 / 1024.0) * cal.t2;
    double var2 =
        (adcT / 131072.0 - cal.t1 / 8192.0) * (adcT / 131072.0 - cal.t1 / 8192.0) * cal.t3;
    const double tFine = var1 + var2;
    const double temperature = tFine / 5120.0;

    var1 = tFine / 2.0 - 64000.0;
    var2 = var1 * var1 * cal.p6 / 32768.0;
    var2 = var2 + var1 * cal.p5 * 2.0;
    var2 = var2 / 4.0 + cal.p4 * 65536.0;
    var1 = (cal.p3 * var1 * var1 / 524288.0 + cal.p2 * var1) / 524288.0;
    var1 = (1.0 + var1 / 32768.0) * cal.p1;
    if (var1 == 0.0) {
        throw SensorError("BMP280: ungültige Kalibrierdaten");
    }
    double p = 1048576.0 - adcP;
    p = (p - var2 / 4096.0) * 6250.0 / var1;
    var1 = cal.p9 * p * p / 2147483648.0;
    var2 = p * cal.p8 / 32768.0;
    p = p + (var1 + var2 + cal.p7) / 16.0;
    return {temperature, p};
}

Bmp280::Bmp280(I2cBus& bus, std::uint8_t address) : bus_(bus), address_(address) {
    std::uint8_t chipId = 0;
    try {
        chipId = bus_.readBlock(address_, kRegChipId, 1).at(0);
    } catch (const HardwareError& e) {
        throw SensorError(
            std::format("BMP280 an 0x{:02X} antwortet nicht: {}", address_, e.what()));
    }
    if (chipId != kChipId) {
        throw SensorError(std::format("Unerwartete Chip-ID 0x{:02X} (BMP280 = 0x58)", chipId));
    }
    cal_ = Calibration::fromBytes(bus_.readBlock(address_, kRegCalib, 24));
    bus_.writeByte(address_, kRegConfig, kConfig);
    bus_.writeByte(address_, kRegCtrlMeas, kCtrlMeas);
}

Bmp280::~Bmp280() {
    try {
        bus_.writeByte(address_, kRegCtrlMeas, 0x00);  // Sleep-Modus
    } catch (...) {  // NOLINT(bugprone-empty-catch): Destruktor darf nicht werfen
    }
}

std::vector<Quantity> Bmp280::quantities() const {
    return {Quantity::Temperature, Quantity::Pressure};
}

Readings Bmp280::read() {
    const auto d = bus_.readBlock(address_, kRegData, 6);
    if (d.size() != 6) {
        throw SensorError("BMP280: unvollständige Daten");
    }
    const auto adcP = static_cast<std::int32_t>((d[0] << 12U) | (d[1] << 4U) | (d[2] >> 4U));
    const auto adcT = static_cast<std::int32_t>((d[3] << 12U) | (d[4] << 4U) | (d[5] >> 4U));
    if (adcT == 0x80000) {
        throw SensorError("BMP280: noch keine Messung verfügbar");
    }
    const auto [temperature, pressurePa] = compensate(adcT, adcP, cal_);
    return {{Quantity::Temperature, temperature}, {Quantity::Pressure, pressurePa / 100.0}};
}

}  // namespace destillator::hal
