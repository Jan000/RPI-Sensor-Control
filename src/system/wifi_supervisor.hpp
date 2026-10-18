#pragma once

#include <atomic>
#include <filesystem>
#include <limits>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

#include "core/types.hpp"
#include "system/network.hpp"

namespace destillator::sys {

struct WifiSupervisorConfig {
    bool apEnabled = true;
    AccessPointConfig ap;
    /// So lange ohne WLAN-Verbindung, bevor der Hotspot startet (Zeit für Autoconnect).
    Duration apDelay = std::chrono::seconds{60};
    /// Hotspot in diesem Abstand kurz beenden, um gespeicherte Netze erneut zu versuchen.
    Duration retryInterval = std::chrono::minutes{5};
    /// Nach Benutzeraktivität im Hotspot so lange nicht unterbrechen.
    Duration activityHold = std::chrono::minutes{5};
};

struct ConnectResult {
    std::string ssid;
    bool ok = false;
    std::string message;
    SystemTime at;
};

/// Steuert WLAN-Verbindung und Einrichtungs-Hotspot.
///
/// Ohne WLAN-Verbindung startet nach ``apDelay`` ein Hotspot, über den ein Handy das WLAN
/// einrichten kann. Beim Verbinden wird der Hotspot beendet und bei Fehlschlag wieder
/// gestartet. Sind Profile gespeichert, wird alle ``retryInterval`` geprüft, ob eines davon
/// erreichbar ist – aber nicht, während jemand den Hotspot benutzt.
///
/// Alle Methoden außer den als thread-sicher markierten laufen auf dem Netzwerk-Executor.
class WifiSupervisor {
public:
    WifiSupervisor(Network& network, WifiSupervisorConfig config);

    void tick(SteadyTime now);
    /// Netze; während der Hotspot läuft, die zuletzt gefundenen (Suche dann nicht möglich).
    std::vector<WifiNetwork> networks(bool rescan);
    /// Verbindet (beendet dafür ggf. den Hotspot). Wirft NetworkError.
    void connect(const std::string& ssid, const std::string& password, SteadyTime now);
    void forget(const std::string& ssid);
    /// Hotspot von Hand starten/beenden. Beenden unterdrückt den automatischen Start, bis
    /// wieder eine WLAN-Verbindung bestand.
    void setAccessPoint(bool active, SteadyTime now);

    // Thread-sicher:
    [[nodiscard]] NetworkStatus status() const;
    [[nodiscard]] std::optional<ConnectResult> lastConnect() const;
    void noteActivity(SteadyTime now);
    [[nodiscard]] const WifiSupervisorConfig& config() const { return config_; }

private:
    void refresh();
    void startAp(SteadyTime now);
    void stopAp();

    Network& network_;
    WifiSupervisorConfig config_;

    std::optional<SteadyTime> disconnectedSince_;
    SteadyTime apStartedAt_{};
    bool apSuppressed_ = false;
    std::vector<WifiNetwork> cache_;
    std::atomic<SteadyTime::rep> lastActivity_{std::numeric_limits<SteadyTime::rep>::min()};

    mutable std::mutex mutex_;
    NetworkStatus status_;
    std::optional<ConnectResult> lastConnect_;
};

/// Hotspot-Name aus der Maschinen-ID: „Destillator-XXXX“.
std::string defaultAccessPointSsid(const std::filesystem::path& machineId = "/etc/machine-id");

}  // namespace destillator::sys
