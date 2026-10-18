#include "app/runtime.hpp"

#include <spdlog/spdlog.h>

#include "notify/ntfy_notifier.hpp"

namespace destillator::app {
namespace {

Duration seconds(double s) {
    return std::chrono::duration_cast<Duration>(std::chrono::duration<double>(s));
}

}  // namespace

Runtime::Runtime(AppConfig config)
    : config_(std::move(config)),
      store_(std::make_unique<storage::SqliteStore>(config_.storage.path)),
      history_(std::make_unique<storage::HistoryStore>(config_.storage.path, config_.storage)),
      hardware_(std::make_unique<hal::Hardware>(config_.hal)),
      core_(std::make_unique<ThreadExecutor>()),
      io_(std::make_unique<ThreadExecutor>()),
      net_(std::make_unique<ThreadExecutor>()),
      network_(config_.hal.backend == HalConfig::Backend::Mock ? sys::createMockNetwork()
                                                               : sys::createNetworkManager()) {
    if (config_.notify.ntfy.enabled) {
        notifier_ = std::make_unique<notify::NtfyNotifier>(config_.notify.ntfy);
    } else {
        notifier_ = std::make_unique<notify::LogNotifier>();
    }
    sys::WifiSupervisorConfig wifiConfig;
    wifiConfig.ap.ssid =
        config_.network.apSsid.empty() ? sys::defaultAccessPointSsid() : config_.network.apSsid;
    wifiConfig.ap.password = config_.network.apPassword;
    wifiConfig.apDelay = seconds(config_.network.apDelayS);
    wifiConfig.apEnabled = config_.network.apFallback;
    if (wifiConfig.apEnabled && wifiConfig.ap.password.size() < 8) {
        spdlog::warn(
            "Einrichtungs-Hotspot deaktiviert: DESTILLATOR_AP_PASSWORD fehlt "
            "(mind. 8 Zeichen, /etc/destillator/secrets.env)");
        wifiConfig.apEnabled = false;
    }
    wifi_ = std::make_unique<sys::WifiSupervisor>(*network_, wifiConfig);
    store_->closeStaleAlarms();
    if (hardware_->mock()) {
        spdlog::warn("Simulierte Hardware aktiv (hal.backend = \"mock\")");
    }

    // Relais zuerst – sie gehen sofort in den sicheren Zustand.
    std::vector<RelayService::RelayInfo> relays;
    for (const auto& r : config_.relays) {
        relays.push_back({.id = r.id,
                          .name = r.name,
                          .safeState = r.safeState,
                          .output = hardware_->createRelay(r)});
    }

    std::vector<SensorService::SensorInfo> sensorInfos;
    std::vector<SensorPoller::Source> sources;
    for (const auto& s : config_.sensors) {
        sensorInfos.push_back({.id = s.id,
                               .name = s.name,
                               .quantities = hal::driverSpec(s.driver).quantities,
                               .faultAfter = s.faultAfter});
        sources.push_back({.id = s.id, .interval = seconds(s.intervalS), .factory = [this, s] {
                               return hardware_->createSensor(s);
                           }});
    }

    sensors_ = std::make_unique<SensorService>(bus_, *store_, sensorInfos);
    relays_ = std::make_unique<RelayService>(bus_, *store_, std::move(relays));
    alarms_ = std::make_unique<AlarmManager>(*core_, bus_, *store_, *notifier_,
                                             seconds(config_.notify.renotifyCooldownS));
    rules_ = std::make_unique<RuleEngine>(*core_, bus_, *sensors_, *relays_, *alarms_, *store_);
    poller_ = std::make_unique<SensorPoller>(std::move(sources), *core_, *sensors_);

    historySubscription_ = bus_.subscribe([this](const Event& e) {
        if (const auto* ch = std::get_if<ChannelEvent>(&e)) {
            const auto& st = ch->state;
            if (st.status == ChannelStatus::Ok && st.value && st.updatedAt) {
                history_->record(st.channel.id, *st.updatedAt, *st.value);
            }
        }
    });
}

Runtime::~Runtime() {
    stop();
}

void Runtime::start() {
    io_->scheduleEvery(seconds(config_.storage.flushIntervalS), [this] {
        try {
            history_->flush();
        } catch (const std::exception& e) {
            spdlog::error("Historie speichern fehlgeschlagen: {}", e.what());
        }
    });
    const auto purge = [this] {
        try {
            history_->purge(std::chrono::system_clock::now());
        } catch (const std::exception& e) {
            spdlog::error("Historie bereinigen fehlgeschlagen: {}", e.what());
        }
    };
    io_->post(purge);
    io_->scheduleEvery(std::chrono::hours{1}, purge);
    net_->post([this] { wifi_->tick(net_->now()); });
    net_->scheduleEvery(std::chrono::seconds{10}, [this] { wifi_->tick(net_->now()); });
    poller_->start();
    spdlog::info("Gestartet: {} Sensor(en), {} Relais", config_.sensors.size(),
                 config_.relays.size());
}

void Runtime::stop() {
    if (stopped_) {
        return;
    }
    stopped_ = true;
    spdlog::info("Fahre herunter …");
    poller_->stop();
    try {
        submit(*core_, [this] {
            relays_->allToSafeState();
            bus_.unsubscribe(historySubscription_);
        }).get();
    } catch (const std::exception& e) {
        spdlog::error("Sicherer Zustand beim Beenden fehlgeschlagen: {}", e.what());
    }
    core_->stop();
    io_->stop();
    net_->stop();
    history_->flush();
}

bool Runtime::pollerAlive(Duration maxAge) const {
    return std::chrono::steady_clock::now() - poller_->heartbeat() < maxAge;
}

}  // namespace destillator::app
