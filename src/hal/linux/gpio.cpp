#include "hal/linux/gpio.hpp"

#include <format>
#include <gpiod.hpp>

namespace destillator::hal::linux_hw {
namespace {

gpiod::line::value toValue(bool on) {
    return on ? gpiod::line::value::ACTIVE : gpiod::line::value::INACTIVE;
}

}  // namespace

GpioOutput::GpioOutput(const std::string& chipPath, unsigned pin, bool activeHigh, bool initial)
    : pin_(pin), on_(initial) {
    try {
        gpiod::chip chip{chipPath};
        gpiod::line_settings settings;
        settings.set_direction(gpiod::line::direction::OUTPUT)
            .set_active_low(!activeHigh)
            .set_output_value(toValue(initial));
        request_ = std::make_unique<gpiod::line_request>(
            chip.prepare_request()
                .set_consumer("destillator")
                .add_line_settings(gpiod::line::offset{pin}, settings)
                .do_request());
    } catch (const std::exception& e) {
        throw HardwareError(std::format("GPIO{} ({}) nicht nutzbar: {}", pin, chipPath, e.what()));
    }
}

GpioOutput::~GpioOutput() {
    if (request_) {
        try {
            request_->release();
        } catch (...) {  // NOLINT(bugprone-empty-catch): Destruktor darf nicht werfen
        }
    }
}

void GpioOutput::set(bool on) {
    try {
        request_->set_value(gpiod::line::offset{pin_}, toValue(on));
    } catch (const std::exception& e) {
        throw HardwareError(std::format("GPIO{} schalten fehlgeschlagen: {}", pin_, e.what()));
    }
    on_ = on;
}

}  // namespace destillator::hal::linux_hw
