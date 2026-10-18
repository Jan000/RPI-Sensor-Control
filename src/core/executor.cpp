#include "core/executor.hpp"

#include <spdlog/spdlog.h>

#include <algorithm>

namespace destillator {
namespace {

void runGuarded(const Executor::Task& task) {
    try {
        task();
    } catch (const std::exception& e) {
        spdlog::error("Unbehandelte Ausnahme im Executor: {}", e.what());
    }
}

template <typename Map>
void eraseId(Map& timers, Executor::TimerId id) {
    auto it =
        std::ranges::find_if(timers, [id](const auto& entry) { return entry.second.id == id; });
    if (it != timers.end()) {
        timers.erase(it);
    }
}

}  // namespace

ThreadExecutor::ThreadExecutor() : thread_([this] { run(); }) {
}

ThreadExecutor::~ThreadExecutor() {
    stop();
}

void ThreadExecutor::post(Task task) {
    add(now(), Duration::zero(), std::move(task));
}

Executor::TimerId ThreadExecutor::schedule(Duration delay, Task task) {
    return add(now() + delay, Duration::zero(), std::move(task));
}

Executor::TimerId ThreadExecutor::scheduleEvery(Duration interval, Task task) {
    return add(now() + interval, interval, std::move(task));
}

void ThreadExecutor::cancel(TimerId id) {
    const std::lock_guard lock{mutex_};
    eraseId(timers_, id);
}

SteadyTime ThreadExecutor::now() const {
    return std::chrono::steady_clock::now();
}

void ThreadExecutor::stop() {
    {
        const std::lock_guard lock{mutex_};
        if (stopping_) {
            return;
        }
        stopping_ = true;
    }
    cv_.notify_all();
    if (thread_.joinable()) {
        thread_.join();
    }
}

Executor::TimerId ThreadExecutor::add(SteadyTime due, Duration interval, Task task) {
    TimerId id = 0;
    {
        const std::lock_guard lock{mutex_};
        id = nextId_++;
        timers_.emplace(due, Timer{id, interval, std::move(task)});
    }
    cv_.notify_one();
    return id;
}

void ThreadExecutor::run() {
    std::unique_lock lock{mutex_};
    while (true) {
        if (stopping_) {
            // Nur sofort fällige Aufgaben (posts) noch abarbeiten, Timer verwerfen.
            const auto current = now();
            while (!timers_.empty() && timers_.begin()->first <= current &&
                   timers_.begin()->second.interval == Duration::zero()) {
                auto node = timers_.extract(timers_.begin());
                lock.unlock();
                runGuarded(node.mapped().task);
                lock.lock();
            }
            return;
        }
        if (timers_.empty()) {
            cv_.wait(lock);
            continue;
        }
        const auto due = timers_.begin()->first;
        if (due > now()) {
            cv_.wait_until(lock, due);
            continue;
        }
        auto node = timers_.extract(timers_.begin());
        Timer timer = std::move(node.mapped());
        if (timer.interval > Duration::zero()) {
            // Wiederkehrend: Kopie der Aufgabe einplanen, bevor sie läuft.
            timers_.emplace(due + timer.interval, Timer{timer.id, timer.interval, timer.task});
        }
        lock.unlock();
        runGuarded(timer.task);
        lock.lock();
    }
}

void ManualExecutor::post(Task task) {
    timers_.emplace(now_, Timer{nextId_++, Duration::zero(), std::move(task)});
}

Executor::TimerId ManualExecutor::schedule(Duration delay, Task task) {
    const auto id = nextId_++;
    timers_.emplace(now_ + delay, Timer{id, Duration::zero(), std::move(task)});
    return id;
}

Executor::TimerId ManualExecutor::scheduleEvery(Duration interval, Task task) {
    const auto id = nextId_++;
    timers_.emplace(now_ + interval, Timer{id, interval, std::move(task)});
    return id;
}

void ManualExecutor::cancel(TimerId id) {
    eraseId(timers_, id);
}

void ManualExecutor::runPending() {
    while (!timers_.empty() && timers_.begin()->first <= now_) {
        auto node = timers_.extract(timers_.begin());
        Timer timer = std::move(node.mapped());
        if (timer.interval > Duration::zero()) {
            timers_.emplace(node.key() + timer.interval,
                            Timer{timer.id, timer.interval, timer.task});
        }
        runGuarded(timer.task);
    }
}

void ManualExecutor::advance(Duration d) {
    const auto target = now_ + d;
    while (!timers_.empty() && timers_.begin()->first <= target) {
        now_ = std::max(now_, timers_.begin()->first);
        runPending();
    }
    now_ = target;
    runPending();
}

}  // namespace destillator
