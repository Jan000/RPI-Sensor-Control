#pragma once

#include <atomic>
#include <mutex>
#include <optional>
#include <string>

#include "hal/interfaces.hpp"

namespace destillator::hal {

/// Simulierter Sensor: langsam schwankende Werte; für Tests per ``setValues``/``setFault``
/// steuerbar.
class MockSensor final : public SensorDevice {
public:
    MockSensor(std::vector<Quantity> quantities, std::uint32_t seed);

    [[nodiscard]] std::vector<Quantity> quantities() const override { return quantities_; }
    Readings read() override;

    void setValues(Readings values);
    void setFault(std::optional<std::string> fault);

private:
    std::vector<Quantity> quantities_;
    double phase_;
    SteadyTime start_;
    std::mutex mutex_;
    std::optional<Readings> values_;
    std::optional<std::string> fault_;
};

class MockOutput final : public BinaryOutput {
public:
    explicit MockOutput(bool initial = false) : on_(initial) {}

    [[nodiscard]] bool isOn() const override { return on_; }
    void set(bool on) override { on_ = on; }

private:
    std::atomic<bool> on_;
};

}  // namespace destillator::hal
