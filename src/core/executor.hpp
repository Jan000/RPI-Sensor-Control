#pragma once

#include <condition_variable>
#include <cstdint>
#include <functional>
#include <future>
#include <map>
#include <mutex>
#include <thread>
#include <type_traits>
#include <utility>

#include "core/types.hpp"

namespace destillator {

/// Führt Aufgaben sequenziell aus. Der gesamte Core-Zustand wird nur auf dem
/// Executor-Thread verändert – dadurch braucht der Core keine eigenen Locks.
class Executor {
public:
    using Task = std::function<void()>;
    using TimerId = std::uint64_t;

    Executor() = default;
    Executor(const Executor&) = delete;
    Executor& operator=(const Executor&) = delete;
    Executor(Executor&&) = delete;
    Executor& operator=(Executor&&) = delete;
    virtual ~Executor() = default;

    virtual void post(Task task) = 0;
    virtual TimerId schedule(Duration delay, Task task) = 0;
    virtual TimerId scheduleEvery(Duration interval, Task task) = 0;
    virtual void cancel(TimerId id) = 0;
    [[nodiscard]] virtual SteadyTime now() const = 0;
};

/// Führt ``fn`` auf dem Executor aus und liefert das Ergebnis als Future.
template <typename Fn>
auto submit(Executor& ex, Fn fn) -> std::future<std::invoke_result_t<Fn>> {
    using R = std::invoke_result_t<Fn>;
    auto task = std::make_shared<std::packaged_task<R()>>(std::move(fn));
    auto future = task->get_future();
    ex.post([task] { (*task)(); });
    return future;
}

/// Executor mit eigenem Thread.
class ThreadExecutor final : public Executor {
public:
    ThreadExecutor();
    ~ThreadExecutor() override;

    void post(Task task) override;
    TimerId schedule(Duration delay, Task task) override;
    TimerId scheduleEvery(Duration interval, Task task) override;
    void cancel(TimerId id) override;
    [[nodiscard]] SteadyTime now() const override;

    /// Arbeitet die Warteschlange ab und beendet den Thread.
    void stop();

private:
    struct Timer {
        TimerId id;
        Duration interval;  // 0 = einmalig
        Task task;
    };

    TimerId add(SteadyTime due, Duration interval, Task task);
    void run();

    std::mutex mutex_;
    std::condition_variable cv_;
    std::multimap<SteadyTime, Timer> timers_;
    TimerId nextId_ = 1;
    bool stopping_ = false;
    std::thread thread_;
};

/// Deterministischer Executor für Tests: Zeit läuft nur über ``advance``.
class ManualExecutor final : public Executor {
public:
    void post(Task task) override;
    TimerId schedule(Duration delay, Task task) override;
    TimerId scheduleEvery(Duration interval, Task task) override;
    void cancel(TimerId id) override;
    [[nodiscard]] SteadyTime now() const override { return now_; }

    /// Führt alle fälligen Aufgaben aus.
    void runPending();
    /// Stellt die Uhr vor und führt dabei fällige Aufgaben aus.
    void advance(Duration d);

private:
    struct Timer {
        TimerId id;
        Duration interval;
        Task task;
    };
    std::multimap<SteadyTime, Timer> timers_;
    SteadyTime now_{};
    TimerId nextId_ = 1;
};

}  // namespace destillator
