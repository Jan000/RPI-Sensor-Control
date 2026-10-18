#include "hal/max31865.hpp"

#include <array>
#include <cmath>
#include <format>
#include <utility>

namespace destillator::hal {
namespace {

// Register (Lesen: Adresse, Schreiben: Adresse | 0x80)
constexpr std::uint8_t kRegConfig = 0x00;
constexpr std::uint8_t kRegRtdMsb = 0x01;
constexpr std::uint8_t kRegHighFaultMsb = 0x03;
constexpr std::uint8_t kRegFaultStatus = 0x07;
constexpr std::uint8_t kWrite = 0x80;

constexpr std::uint8_t kCfgVbias = 0x80;
constexpr std::uint8_t kCfgAutoConvert = 0x40;
constexpr std::uint8_t kCfg3Wire = 0x10;
constexpr std::uint8_t kCfgFaultClear = 0x02;
constexpr std::uint8_t kCfgFilter50Hz = 0x01;

// Callendar-Van-Dusen-Koeffizienten nach IEC 60751
constexpr double kA = 3.9083e-3;
constexpr double kB = -5.775e-7;
constexpr double kC = -4.183e-12;

}  // namespace

namespace rtd {

double resistance(double tempC, double r0) {
    const double c = tempC < 0 ? kC : 0.0;
    return r0 * (1 + kA * tempC + kB * tempC * tempC + c * (tempC - 100) * std::pow(tempC, 3));
}

double temperature(double resistance, double r0) {
    const double ratio = resistance / r0;
    const double discriminant = kA * kA - 4 * kB * (1 - ratio);
    if (discriminant < 0) {
        throw SensorError(std::format("Widerstand {:.2f} Ω außerhalb der Kennlinie", resistance));
    }
    double t = (-kA + std::sqrt(discriminant)) / (2 * kB);
    if (t >= 0) {
        return t;
    }
    // Unter 0 °C: Newton-Iteration auf der vollständigen Gleichung inkl. C-Term.
    for (int i = 0; i < 20; ++i) {
        const double f = rtd::resistance(t, r0) - resistance;
        const double df = r0 * (kA + 2 * kB * t + kC * (4 * std::pow(t, 3) - 300 * t * t));
        const double step = f / df;
        t -= step;
        if (std::abs(step) < 1e-6) {
            break;
        }
    }
    return t;
}

std::vector<std::string> decodeFaults(std::uint8_t status) {
    static constexpr std::array<std::pair<std::uint8_t, const char*>, 6> kBits{{
        {0x80, "RTD-Widerstand über oberer Schwelle (Fühler offen?)"},
        {0x40, "RTD-Widerstand unter unterer Schwelle (Kurzschluss?)"},
        {0x20, "REFIN- > 0,85 x VBIAS"},
        {0x10, "REFIN- < 0,85 x VBIAS (FORCE- offen)"},
        {0x08, "RTDIN- < 0,85 x VBIAS (FORCE- offen)"},
        {0x04, "Über-/Unterspannung"},
    }};
    std::vector<std::string> out;
    for (const auto& [bit, text] : kBits) {
        if ((status & bit) != 0) {
            out.emplace_back(text);
        }
    }
    return out;
}

}  // namespace rtd

Max31865::Max31865(std::unique_ptr<SpiDevice> spi, Options options)
    : spi_(std::move(spi)), options_(options) {
    if (options_.wires < 2 || options_.wires > 4) {
        throw HardwareError("MAX31865: wires muss 2, 3 oder 4 sein");
    }
    if (options_.filterHz != 50 && options_.filterHz != 60) {
        throw HardwareError("MAX31865: filter_hz muss 50 oder 60 sein");
    }
    config_ = kCfgVbias | kCfgAutoConvert;
    if (options_.wires == 3) {
        config_ |= kCfg3Wire;
    }
    if (options_.filterHz == 50) {
        config_ |= kCfgFilter50Hz;
    }
    // Fehlerschwellen voll öffnen, damit nur echte Leitungsfehler melden.
    const std::array<std::uint8_t, 5> thresholds{kRegHighFaultMsb | kWrite, 0xFF, 0xFF, 0x00,
                                                 0x00};
    spi_->transfer(thresholds);
    writeConfig(config_ | kCfgFaultClear);
}

Max31865::~Max31865() {
    try {
        writeConfig(0x00);  // Bias aus – vermeidet Eigenerwärmung des Fühlers
    } catch (...) {  // NOLINT(bugprone-empty-catch): Destruktor darf nicht werfen
    }
}

std::vector<Quantity> Max31865::quantities() const { return {Quantity::Temperature}; }

Readings Max31865::read() {
    const std::array<std::uint8_t, 3> request{kRegRtdMsb, 0, 0};
    const auto rx = spi_->transfer(request);
    if (rx.size() != 3) {
        throw SensorError("SPI-Übertragung unvollständig");
    }
    if ((rx[2] & 0x01) != 0) {
        const std::array<std::uint8_t, 2> faultReq{kRegFaultStatus, 0};
        const auto status = spi_->transfer(faultReq).at(1);
        writeConfig(config_ | kCfgFaultClear);
        auto faults = rtd::decodeFaults(status);
        std::string message = faults.empty() ? std::format("unbekannter Fehler (0x{:02X})", status)
                                             : faults.front();
        for (std::size_t i = 1; i < faults.size(); ++i) {
            message += "; " + faults[i];
        }
        throw SensorError(message);
    }
    const unsigned raw = ((static_cast<unsigned>(rx[1]) << 8U) | rx[2]) >> 1U;
    if (raw == 0 || raw == 0x7FFF) {
        throw SensorError("Rohwert am Anschlag – Verkabelung prüfen");
    }
    const double resistance = raw * options_.rRef / 32768.0;
    return {{Quantity::Temperature, rtd::temperature(resistance, options_.rNominal)}};
}

void Max31865::writeConfig(std::uint8_t value) {
    const std::array<std::uint8_t, 2> data{kRegConfig | kWrite, value};
    spi_->transfer(data);
}

}  // namespace destillator::hal
