#pragma once

#include <memory>
#include <mutex>

#include "app/sensor_poller.hpp"
#include "core/alarm_manager.hpp"
#include "core/config.hpp"
#include "core/events.hpp"
#include "core/executor.hpp"
#include "core/relay_service.hpp"
#include "core/rule_engine.hpp"
#include "core/sensor_service.hpp"
#include "hal/hardware.hpp"
#include "storage/history_store.hpp"
#include "storage/sqlite_store.hpp"
#include "system/network.hpp"

namespace destillator::app {

/// Verdrahtet alle Komponenten und steuert Start/Stopp.
///
/// Threads: ``core`` (gesamter Domänenzustand), ``io`` (Historie schreiben/lesen),
/// ``net`` (WLAN-Verwaltung, kann Sekunden blockieren), Sensor-Poller sowie die
/// HTTP-Threads des Servers.
class Runtime {
public:
    explicit Runtime(AppConfig config);
    ~Runtime();
    Runtime(const Runtime&) = delete;
    Runtime& operator=(const Runtime&) = delete;
    Runtime(Runtime&&) = delete;
    Runtime& operator=(Runtime&&) = delete;

    void start();
    /// Relais in den sicheren Zustand, Historie sichern, Threads beenden.
    void stop();

    [[nodiscard]] const AppConfig& config() const { return config_; }
    Executor& core() { return *core_; }
    Executor& io() { return *io_; }
    EventBus& bus() { return bus_; }
    storage::TokenStore& tokens() { return *store_; }
    storage::HistoryStore& history() { return *history_; }
    AlarmLog& alarmLog() { return *store_; }
    Notifier& notifier() { return *notifier_; }

    // Netzwerk: ``network()`` nur auf ``net()`` verwenden.
    Executor& net() { return *net_; }
    sys::Network& network() { return *network_; }
    /// Zuletzt ermittelter Netzwerkstatus (sofort verfügbar, von jedem Thread).
    [[nodiscard]] sys::NetworkStatus networkStatus() const;
    /// Status neu einlesen – nur auf ``net()`` aufrufen.
    void refreshNetworkStatus();

    // Nur auf dem Core-Executor verwenden:
    SensorService& sensors() { return *sensors_; }
    RelayService& relays() { return *relays_; }
    AlarmManager& alarms() { return *alarms_; }
    RuleEngine& rules() { return *rules_; }

    /// Für den systemd-Watchdog: Poller-Thread lebt und läuft.
    [[nodiscard]] bool pollerAlive(Duration maxAge) const;

private:
    AppConfig config_;
    std::unique_ptr<storage::SqliteStore> store_;
    std::unique_ptr<storage::HistoryStore> history_;
    std::unique_ptr<Notifier> notifier_;
    std::unique_ptr<hal::Hardware> hardware_;
    std::unique_ptr<ThreadExecutor> core_;
    std::unique_ptr<ThreadExecutor> io_;
    std::unique_ptr<ThreadExecutor> net_;
    std::unique_ptr<sys::Network> network_;
    mutable std::mutex networkMutex_;
    sys::NetworkStatus networkStatus_;
    EventBus bus_;
    std::unique_ptr<SensorService> sensors_;
    std::unique_ptr<RelayService> relays_;
    std::unique_ptr<AlarmManager> alarms_;
    std::unique_ptr<RuleEngine> rules_;
    std::unique_ptr<SensorPoller> poller_;
    EventBus::SubscriptionId historySubscription_ = 0;
    bool stopped_ = false;
};

}  // namespace destillator::app
