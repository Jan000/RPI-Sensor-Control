#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>

#include "hal/max31865.hpp"

using namespace destillator;
using namespace destillator::hal;

namespace {

struct TableEntry {
    double resistance;
    double temperature;
};

class RtdTable : public ::testing::TestWithParam<TableEntry> {};

// Grundwerte nach IEC 60751 (PT100)
INSTANTIATE_TEST_SUITE_P(Iec60751, RtdTable,
                         ::testing::Values(TableEntry{100.0, 0.0}, TableEntry{119.397, 50.0},
                                           TableEntry{138.5055, 100.0}, TableEntry{175.856, 200.0},
                                           TableEntry{80.306, -50.0}, TableEntry{60.256, -100.0},
                                           TableEntry{18.520, -200.0}),
                         [](const auto& p) { return std::to_string(p.index); });

TEST_P(RtdTable, TemperatureFromResistance) {
    EXPECT_NEAR(rtd::temperature(GetParam().resistance, 100.0), GetParam().temperature, 0.01);
}

TEST(Rtd, RoundTrip) {
    for (const double t : {-150.0, -12.3, 0.0, 37.5, 250.0}) {
        EXPECT_NEAR(rtd::temperature(rtd::resistance(t, 100.0), 100.0), t, 1e-4);
    }
}

TEST(Rtd, DecodeFaults) {
    EXPECT_EQ(rtd::decodeFaults(0xFC).size(), 6U);
}

/// Simuliert die Register des MAX31865.
class FakeSpi final : public SpiDevice {
public:
    FakeSpi(std::uint16_t rtdWord, std::uint8_t faultStatus,
            std::vector<std::vector<std::uint8_t>>& writes)
        : rtdWord_(rtdWord), faultStatus_(faultStatus), writes_(writes) {}

    std::vector<std::uint8_t> transfer(std::span<const std::uint8_t> data) override {
        std::vector<std::uint8_t> rx(data.size(), 0);
        if ((data[0] & 0x80U) != 0) {
            writes_.emplace_back(data.begin(), data.end());
        } else if (data[0] == 0x01) {
            rx[1] = static_cast<std::uint8_t>(rtdWord_ >> 8U);
            rx[2] = static_cast<std::uint8_t>(rtdWord_ & 0xFFU);
        } else if (data[0] == 0x07) {
            rx[1] = faultStatus_;
        }
        return rx;
    }

private:
    std::uint16_t rtdWord_;
    std::uint8_t faultStatus_;
    std::vector<std::vector<std::uint8_t>>& writes_;
};

std::uint16_t wordFor(double resistance, double rRef = 430.0) {
    return static_cast<std::uint16_t>(std::lround(resistance / rRef * 32768.0) << 1);
}

TEST(Max31865, ConfiguresThreeWireAnd50Hz) {
    std::vector<std::vector<std::uint8_t>> writes;
    Max31865 sensor{std::make_unique<FakeSpi>(wordFor(100.0), 0, writes), {.csPin = 8, .wires = 3}};
    const std::vector<std::uint8_t> expected{0x80, 0x80 | 0x40 | 0x10 | 0x02 | 0x01};
    EXPECT_NE(std::ranges::find(writes, expected), writes.end());
}

TEST(Max31865, ReadsTemperature) {
    std::vector<std::vector<std::uint8_t>> writes;
    Max31865 sensor{std::make_unique<FakeSpi>(wordFor(138.5055), 0, writes), {.csPin = 8}};
    EXPECT_NEAR(sensor.read().at(Quantity::Temperature), 100.0, 0.05);
}

TEST(Max31865, FaultBitRaisesDescriptiveError) {
    std::vector<std::vector<std::uint8_t>> writes;
    Max31865 sensor{std::make_unique<FakeSpi>(wordFor(100.0) | 1U, 0x80, writes), {.csPin = 8}};
    try {
        sensor.read();
        FAIL() << "SensorError erwartet";
    } catch (const SensorError& e) {
        EXPECT_NE(std::string{e.what()}.find("oberer Schwelle"), std::string::npos);
    }
}

}  // namespace
