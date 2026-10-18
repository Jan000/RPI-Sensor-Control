#pragma once

#include <cstdint>
#include <utility>
#include <vector>

#include "hal/interfaces.hpp"

namespace destillator::hal {

/// Bosch BMP280 (Temperatur + Luftdruck) über I2C, Normalmodus.
class Bmp280 final : public SensorDevice {
public:
    struct Calibration {
        std::uint16_t t1;
        std::int16_t t2, t3;
        std::uint16_t p1;
        std::int16_t p2, p3, p4, p5, p6, p7, p8, p9;

        static Calibration fromBytes(const std::vector<std::uint8_t>& data);
    };

    /// Kompensationsformeln (Gleitkomma) aus dem Datenblatt, Abschnitt 8.1.
    /// Liefert (Temperatur °C, Druck Pa).
    static std::pair<double, double> compensate(std::int32_t adcT, std::int32_t adcP,
                                                const Calibration& cal);

    Bmp280(I2cBus& bus, std::uint8_t address);
    ~Bmp280() override;

    [[nodiscard]] std::vector<Quantity> quantities() const override;
    Readings read() override;

private:
    I2cBus& bus_;
    std::uint8_t address_;
    Calibration cal_{};
};

}  // namespace destillator::hal
