#pragma once

#include <condition_variable>
#include <deque>
#include <mutex>
#include <thread>

#include "core/config.hpp"
#include "core/ports.hpp"

namespace destillator::notify {

/// Push-Benachrichtigungen über ntfy (https://ntfy.sh oder selbst gehostet).
/// Versand in eigenem Thread mit Wiederholungen – der Aufrufer wird nie blockiert.
class NtfyNotifier final : public Notifier {
public:
    explicit NtfyNotifier(NtfyConfig config);
    ~NtfyNotifier() override;

    void notify(const Notification& notification) override;

    /// JSON-Nutzlast für die ntfy-Publish-API (öffentlich für Tests).
    [[nodiscard]] std::string payload(const Notification& notification) const;

private:
    void run();
    bool send(const Notification& notification) const;

    NtfyConfig config_;
    std::mutex mutex_;
    std::condition_variable cv_;
    std::deque<Notification> queue_;
    bool stopping_ = false;
    std::thread thread_;
};

/// Platzhalter, wenn keine Push-Benachrichtigung konfiguriert ist (nur Log).
class LogNotifier final : public Notifier {
public:
    void notify(const Notification& notification) override;
};

}  // namespace destillator::notify
