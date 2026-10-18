#pragma once

#include <memory>
#include <string>

#include "hal/interfaces.hpp"

namespace gpiod {
class line_request;
}

namespace destillator::hal::linux_hw {

/// Ausgangsleitung über das GPIO-Character-Device (libgpiod v2).
/// ``set(true)`` schaltet den *logisch aktiven* Zustand (Active-Low wird berücksichtigt).
class GpioOutput final : public BinaryOutput {
public:
    GpioOutput(const std::string& chipPath, unsigned pin, bool activeHigh, bool initial);
    ~GpioOutput() override;

    [[nodiscard]] bool isOn() const override { return on_; }
    void set(bool on) override;

private:
    std::unique_ptr<gpiod::line_request> request_;
    unsigned pin_;
    bool on_;
};

}  // namespace destillator::hal::linux_hw
