#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "hal/interfaces.hpp"

namespace destillator::hal {

/// MAX31865 RTD-Digital-Wandler (PT100/PT1000) im Dauerwandlungsmodus.
class Max31865 final : public SensorDevice {
public:
    struct Options {
        unsigned csPin = 0;
        int wires = 3;            ///< 2, 3 oder 4
        double rRef = 430.0;      ///< Referenzwiderstand auf dem Board
        double rNominal = 100.0;  ///< R0 des Fühlers (PT100 = 100)
        int filterHz = 50;        ///< 50 oder 60
    };

    Max31865(std::unique_ptr<SpiDevice> spi, Options options);
    ~Max31865() override;

    [[nodiscard]] std::vector<Quantity> quantities() const override;
    Readings read() override;

private:
    void writeConfig(std::uint8_t value);

    std::unique_ptr<SpiDevice> spi_;
    Options options_;
    std::uint8_t config_ = 0;
};

namespace rtd {
/// Widerstand eines Platin-Messwiderstands bei ``tempC`` (IEC 60751).
double resistance(double tempC, double r0);
/// Temperatur aus Widerstand (Callendar-Van-Dusen, unter 0 °C per Newton-Iteration).
double temperature(double resistance, double r0);
/// Beschreibungen der gesetzten Bits im Fault-Status-Register.
std::vector<std::string> decodeFaults(std::uint8_t status);
}  // namespace rtd

}  // namespace destillator::hal
