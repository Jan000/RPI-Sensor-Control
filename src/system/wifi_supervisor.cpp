#include "system/wifi_supervisor.hpp"

#include <spdlog/spdlog.h>

#include <algorithm>
#include <cctype>
#include <fstream>

namespace destillator::sys {

WifiSupervisor::WifiSupervisor(Network& network, WifiSupervisorConfig config)
    : network_(network), config_(std::move(config)) {
}

void WifiSupervisor::refresh() {
    NetworkStatus s;
    try {
        s = network_.status();
    } catch (const NetworkError& e) {
        spdlog::debug("Netzwerkstatus nicht verfügbar: {}", e.what());
    }
    const std::lock_guard lock{mutex_};
    status_ = s;
}

void WifiSupervisor::tick(SteadyTime now) {
    refresh();
    const auto s = status();
    if (!config_.apEnabled || !s.wifiAvailable) {
        disconnectedSince_.reset();
        return;
    }
    if (s.wifiConnected) {
        disconnectedSince_.reset();
        apSuppressed_ = false;
        return;
    }
    if (s.apActive) {
        const auto lastActivity = SteadyTime{Duration{lastActivity_.load()}};
        const bool idle = lastActivity_.load() == std::numeric_limits<SteadyTime::rep>::min() ||
                          now - lastActivity >= config_.activityHold;
        if (now - apStartedAt_ >= config_.retryInterval && idle && network_.hasKnownNetworks()) {
            spdlog::info("WLAN: Hotspot pausiert – versuche gespeicherte Netze");
            stopAp();
            disconnectedSince_ = now;
        }
        return;
    }
    if (apSuppressed_) {
        return;
    }
    if (!disconnectedSince_) {
        disconnectedSince_ = now;
        return;
    }
    if (now - *disconnectedSince_ >= config_.apDelay) {
        startAp(now);
    }
}

void WifiSupervisor::startAp(SteadyTime now) {
    try {
        cache_ = network_.networks(true);  // im Hotspot-Betrieb ist keine Suche möglich
    } catch (const NetworkError& e) {
        spdlog::debug("WLAN-Suche vor Hotspot-Start fehlgeschlagen: {}", e.what());
    }
    try {
        network_.startAccessPoint(config_.ap);
        apStartedAt_ = now;
    } catch (const NetworkError& e) {
        spdlog::warn("Hotspot nicht gestartet: {}", e.what());
        disconnectedSince_ = now;  // später erneut versuchen
    }
    refresh();
}

void WifiSupervisor::stopAp() {
    try {
        network_.stopAccessPoint();
    } catch (const NetworkError& e) {
        spdlog::warn("Hotspot nicht beendet: {}", e.what());
    }
    refresh();
}

std::vector<WifiNetwork> WifiSupervisor::networks(bool rescan) {
    if (status().apActive) {
        return cache_;
    }
    cache_ = network_.networks(rescan);
    return cache_;
}

void WifiSupervisor::connect(const std::string& ssid, const std::string& password, SteadyTime now) {
    const bool wasAp = status().apActive;
    if (wasAp) {
        stopAp();
        try {
            network_.networks(true);     // Netze nach dem Hotspot neu suchen
        } catch (const NetworkError&) {  // NOLINT(bugprone-empty-catch): connect meldet den Fehler
        }
    }
    try {
        network_.connect(ssid, password);
    } catch (const NetworkError& e) {
        {
            const std::lock_guard lock{mutex_};
            lastConnect_ = ConnectResult{ssid, false, e.what(), std::chrono::system_clock::now()};
        }
        if (wasAp && config_.apEnabled) {
            startAp(now);
        } else {
            refresh();
        }
        throw;
    }
    {
        const std::lock_guard lock{mutex_};
        lastConnect_ = ConnectResult{ssid, true, "Verbunden", std::chrono::system_clock::now()};
    }
    apSuppressed_ = false;
    disconnectedSince_.reset();
    refresh();
}

void WifiSupervisor::forget(const std::string& ssid) {
    network_.forget(ssid);
    refresh();
}

void WifiSupervisor::setAccessPoint(bool active, SteadyTime now) {
    if (active) {
        apSuppressed_ = false;
        startAp(now);
        if (!status().apActive) {
            throw NetworkError("Hotspot konnte nicht gestartet werden");
        }
    } else {
        apSuppressed_ = true;
        stopAp();
    }
}

NetworkStatus WifiSupervisor::status() const {
    const std::lock_guard lock{mutex_};
    return status_;
}

std::optional<ConnectResult> WifiSupervisor::lastConnect() const {
    const std::lock_guard lock{mutex_};
    return lastConnect_;
}

void WifiSupervisor::noteActivity(SteadyTime now) {
    lastActivity_ = now.time_since_epoch().count();
}

std::string defaultAccessPointSsid(const std::filesystem::path& machineId) {
    std::ifstream in{machineId};
    std::string id;
    in >> id;
    std::string suffix;
    for (const char c : id) {
        if (std::isxdigit(static_cast<unsigned char>(c)) != 0) {
            suffix += static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
        }
        if (suffix.size() == 4) {
            break;
        }
    }
    return suffix.size() == 4 ? "Destillator-" + suffix : "Destillator";
}

}  // namespace destillator::sys
