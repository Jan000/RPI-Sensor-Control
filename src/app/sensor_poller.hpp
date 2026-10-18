#pragma once

#include <atomic>
#include <condition_variable>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "core/executor.hpp"
#include "core/sensor_service.hpp"
#include "hal/interfaces.hpp"

namespace destillator::app {

/// Liest alle Sensoren in einem eigenen Thread (blockierende Bus-Zugriffe) und
/// übergibt die Ergebnisse an den SensorService auf dem Core-Executor.
/// Sensoren, deren Initialisierung fehlschlägt, werden periodisch neu versucht.
class SensorPoller {
public:
    using Factory = std::function<std::unique_ptr<hal::SensorDevice>()>;

    struct Source {
        std::string id;
        Duration interval;
        Factory factory;
    };

    SensorPoller(std::vector<Source> sources, Executor& core, SensorService& sensors);
    ~SensorPoller();
    SensorPoller(const SensorPoller&) = delete;
    SensorPoller& operator=(const SensorPoller&) = delete;
    SensorPoller(SensorPoller&&) = delete;
    SensorPoller& operator=(SensorPoller&&) = delete;

    void start();
    void stop();

    /// Zeitpunkt des letzten Schleifendurchlaufs (für den Watchdog).
    [[nodiscard]] SteadyTime heartbeat() const;

private:
    struct Entry {
        Source source;
        std::unique_ptr<hal::SensorDevice> device;
        SteadyTime due;
    };

    void run();
    void poll(Entry& entry);

    std::vector<Entry> entries_;
    Executor& core_;
    SensorService& sensors_;
    std::mutex mutex_;
    std::condition_variable cv_;
    bool stopping_ = false;
    std::atomic<SteadyTime::rep> heartbeat_{0};
    std::thread thread_;
};

}  // namespace destillator::app
