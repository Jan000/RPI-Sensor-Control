#pragma once

#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

#include "core/interface.hpp"

namespace destillator::sys {

/// Fehler bei Netzwerkoperationen; die Meldung ist für Nutzer formuliert.
class NetworkError : public std::runtime_error {
public:
    using std::runtime_error::runtime_error;
};

/// Kein WLAN-Adapter vorhanden (bzw. kein Treiber geladen).
class NoWifiAdapter : public NetworkError {
public:
    NoWifiAdapter() : NetworkError("Kein WLAN-Adapter gefunden") {}
};

struct WifiNetwork {
    std::string ssid;
    int signal = 0;  ///< 0-100 %
    bool secured = false;
    bool supported = true;  ///< false z.B. bei WPA-Enterprise (802.1X)
    bool active = false;
    bool known = false;  ///< gespeichertes Profil vorhanden
};

struct NetworkStatus {
    bool wifiAvailable = false;
    bool wifiConnected = false;
    std::string wifiSsid;
    int wifiSignal = 0;
    std::string wifiIp;
    bool ethernetConnected = false;
    std::string ethernetIp;
    bool apActive = false;  ///< Einrichtungs-Hotspot läuft (dann ist wifiConnected false)
};

/// Einrichtungs-Hotspot (WPA2, IPv4 „shared“ mit DHCP; Adresse 10.42.0.1).
struct AccessPointConfig {
    std::string ssid;
    std::string password;
};

/// Name des NetworkManager-Profils für den Hotspot.
inline constexpr const char* kAccessPointProfile = "destillator-setup";
/// Adresse des Pi im Hotspot-Netz (NetworkManager-Standard für „shared“).
inline constexpr const char* kAccessPointAddress = "10.42.0.1";

/// Netzwerkverwaltung (WLAN einrichten). Blockierend, nicht thread-sicher:
/// wird ausschließlich auf einem eigenen Executor verwendet.
class Network : public Interface {
public:
    virtual NetworkStatus status() = 0;
    /// Sichtbare Netze; ``rescan`` stößt vorher eine neue Suche an (dauert einige Sekunden).
    virtual std::vector<WifiNetwork> networks(bool rescan) = 0;
    /// Verbindet und speichert das Profil (Autoconnect). Wirft NetworkError.
    virtual void connect(const std::string& ssid, const std::string& password) = 0;
    /// Löscht das gespeicherte Profil (trennt eine bestehende Verbindung).
    virtual void forget(const std::string& ssid) = 0;
    /// Gibt es gespeicherte WLAN-Profile (ohne den Hotspot)?
    virtual bool hasKnownNetworks() = 0;
    /// Startet den Hotspot (ersetzt ein evtl. vorhandenes Hotspot-Profil).
    virtual void startAccessPoint(const AccessPointConfig& config) = 0;
    /// Beendet den Hotspot und löscht sein Profil.
    virtual void stopAccessPoint() = 0;
};

/// NetworkManager über D-Bus (System-Bus, Rechte per polkit-Regel).
std::unique_ptr<Network> createNetworkManager();
/// Simulierte Netze für Entwicklung und Tests.
std::unique_ptr<Network> createMockNetwork();

}  // namespace destillator::sys
