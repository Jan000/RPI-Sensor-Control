#include "hal/bmp280.hpp"

#include <gtest/gtest.h>

#include <map>

using namespace destillator;
using namespace destillator::hal;

namespace {

// Beispielwerte aus dem BMP280-Datenblatt, Abschnitt 3.12
const Bmp280::Calibration kCal{27504, 26435, -1000, 36477, -10685, 3024,
                               2855,  140,   -7,    15500, -14600, 6000};

TEST(Bmp280, CompensationMatchesDatasheet) {
    const auto [t, p] = Bmp280::compensate(519888, 415148, kCal);
    EXPECT_NEAR(t, 25.08, 0.01);
    EXPECT_NEAR(p, 100653.27, 1.0);
}

class FakeI2c final : public I2cBus {
public:
    explicit FakeI2c(std::uint8_t chipId) {
        regs_[0xD0] = {chipId};
        auto& cal = regs_[0x88];
        for (const int v : {27504, 26435, -1000, 36477, -10685, 3024, 2855, 140, -7, 15500,
                            -14600, 6000}) {
            const auto u = static_cast<std::uint16_t>(v);
            cal.push_back(static_cast<std::uint8_t>(u & 0xFFU));
            cal.push_back(static_cast<std::uint8_t>(u >> 8U));
        }
        regs_[0xF7] = {0x65, 0x5A, 0xC0, 0x7E, 0xED, 0x00};  // adc_p=415148, adc_t=519888
    }

    std::vector<std::uint8_t> readBlock(std::uint8_t /*address*/, std::uint8_t reg,
                                        std::size_t len) override {
        auto data = regs_.at(reg);
        data.resize(len);
        return data;
    }
    void writeByte(std::uint8_t /*address*/, std::uint8_t reg, std::uint8_t value) override {
        written[reg] = value;
    }

    std::map<std::uint8_t, std::uint8_t> written;

private:
    std::map<std::uint8_t, std::vector<std::uint8_t>> regs_;
};

TEST(Bmp280, ReadsTemperatureAndPressureInHpa) {
    FakeI2c bus{0x58};
    Bmp280 sensor{bus, 0x76};
    const auto values = sensor.read();
    EXPECT_NEAR(values.at(Quantity::Temperature), 25.08, 0.01);
    EXPECT_NEAR(values.at(Quantity::Pressure), 1006.53, 0.01);
    EXPECT_EQ(bus.written.at(0xF4), 0x57);
}

TEST(Bmp280, RejectsWrongChipId) {
    FakeI2c bus{0x60};
    EXPECT_THROW((Bmp280{bus, 0x76}), SensorError);
}

}  // namespace
