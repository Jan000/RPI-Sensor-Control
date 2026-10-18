#include "hal/mock.hpp"

#include <cmath>
#include <numbers>
#include <random>

namespace destillator::hal {

namespace {
double randomPhase(std::uint32_t seed) {
    std::mt19937 rng{seed};
    return std::uniform_real_distribution<double>(0, 2 * std::numbers::pi)(rng);
}
}  // namespace

MockSensor::MockSensor(std::vector<Quantity> quantities, std::uint32_t seed)
    : quantities_(std::move(quantities)),
      phase_(randomPhase(seed)),
      start_(std::chrono::steady_clock::now()) {
}

Readings MockSensor::read() {
    const std::lock_guard lock{mutex_};
    if (fault_) {
        throw SensorError(*fault_);
    }
    if (values_) {
        return *values_;
    }
    const double t =
        std::chrono::duration<double>(std::chrono::steady_clock::now() - start_).count();
    const double wave = std::sin(t / 60.0 + phase_);
    Readings out;
    for (const auto q : quantities_) {
        out[q] = q == Quantity::Temperature ? 22.0 + 5.0 * wave : 1013.0 + 2.0 * wave;
    }
    return out;
}

void MockSensor::setValues(Readings values) {
    const std::lock_guard lock{mutex_};
    values_ = std::move(values);
}

void MockSensor::setFault(std::optional<std::string> fault) {
    const std::lock_guard lock{mutex_};
    fault_ = std::move(fault);
}

}  // namespace destillator::hal
