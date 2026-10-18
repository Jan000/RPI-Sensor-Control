#include "app/sensor_poller.hpp"

#include <spdlog/spdlog.h>

#include <algorithm>

namespace destillator::app {
namespace {

constexpr auto kRetryInit = std::chrono::seconds{15};

}  // namespace

SensorPoller::SensorPoller(std::vector<Source> sources, Executor& core, SensorService& sensors)
    : core_(core), sensors_(sensors) {
    const auto now = std::chrono::steady_clock::now();
    for (auto& s : sources) {
        entries_.push_back({.source = std::move(s), .device = nullptr, .due = now});
    }
}

SensorPoller::~SensorPoller() {
    stop();
}

void SensorPoller::start() {
    heartbeat_ = std::chrono::steady_clock::now().time_since_epoch().count();
    thread_ = std::thread([this] { run(); });
}

void SensorPoller::stop() {
    {
        const std::lock_guard lock{mutex_};
        stopping_ = true;
    }
    cv_.notify_all();
    if (thread_.joinable()) {
        thread_.join();
    }
    entries_.clear();  // Geräte im Besitz des Pollers freigeben (vor den Bussen)
}

SteadyTime SensorPoller::heartbeat() const {
    return SteadyTime{Duration{heartbeat_.load()}};
}

void SensorPoller::run() {
    std::unique_lock lock{mutex_};
    while (!stopping_) {
        const auto now = std::chrono::steady_clock::now();
        heartbeat_ = now.time_since_epoch().count();
        for (auto& entry : entries_) {
            if (entry.due <= now) {
                lock.unlock();
                poll(entry);
                lock.lock();
                if (stopping_) {
                    return;
                }
            }
        }
        const auto next = std::ranges::min_element(entries_, {}, &Entry::due);
        // Spätestens alle 5 s aufwachen, damit der Heartbeat aktuell bleibt.
        auto wakeUp = std::chrono::steady_clock::now() + std::chrono::seconds{5};
        if (next != entries_.end()) {
            wakeUp = std::min(wakeUp, next->due);
        }
        cv_.wait_until(lock, wakeUp, [this] { return stopping_; });
    }
}

void SensorPoller::poll(Entry& entry) {
    const auto& id = entry.source.id;
    const auto started = std::chrono::steady_clock::now();
    if (!entry.device) {
        try {
            entry.device = entry.source.factory();
            spdlog::info("Sensor '{}' initialisiert", id);
        } catch (const std::exception& e) {
            entry.due = started + kRetryInit;
            core_.post([this, id, msg = std::string{e.what()}] {
                sensors_.onError(id, msg, std::chrono::system_clock::now());
            });
            return;
        }
    }
    try {
        auto values = entry.device->read();
        core_.post([this, id, values = std::move(values)] {
            sensors_.onReading(id, values, std::chrono::system_clock::now(), core_.now());
        });
    } catch (const std::exception& e) {
        core_.post([this, id, msg = std::string{e.what()}] {
            sensors_.onError(id, msg, std::chrono::system_clock::now());
        });
    }
    // Feste Taktung ohne Drift; nach langen Hängern nicht "nachholen".
    entry.due = std::max(entry.due + entry.source.interval, started);
}

}  // namespace destillator::app
