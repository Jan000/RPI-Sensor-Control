#include <algorithm>
#include <format>
#include <set>
#include <thread>

#include "system/network.hpp"

namespace destillator::sys {
namespace {

/// Simulierte Netze. Das Passwort für gesicherte Netze ist immer "geheim123".
class MockNetwork final : public Network {
public:
    NetworkStatus status() override {
        NetworkStatus s;
        s.wifiAvailable = true;
        s.ethernetConnected = true;
        s.ethernetIp = "192.168.137.10";
        if (!connected_.empty()) {
            s.wifiConnected = true;
            s.wifiSsid = connected_;
            s.wifiSignal = signalOf(connected_);
            s.wifiIp = "192.168.178.42";
        }
        return s;
    }

    std::vector<WifiNetwork> networks(bool rescan) override {
        if (rescan) {
            std::this_thread::sleep_for(std::chrono::seconds{2});
        }
        std::vector<WifiNetwork> out;
        for (const auto& [ssid, signal, secured] : kNetworks) {
            out.push_back({.ssid = ssid,
                           .signal = signal,
                           .secured = secured,
                           .supported = ssid != "Firma-802.1X",
                           .active = ssid == connected_,
                           .known = known_.contains(ssid)});
        }
        std::ranges::sort(out, [](const auto& a, const auto& b) {
            return a.active != b.active ? a.active : a.signal > b.signal;
        });
        return out;
    }

    void connect(const std::string& ssid, const std::string& password) override {
        const auto it = std::ranges::find(kNetworks, ssid, &Entry::ssid);
        if (it == kNetworks.end()) {
            throw NetworkError(std::format("Netz „{}“ nicht in Reichweite", ssid));
        }
        std::this_thread::sleep_for(std::chrono::seconds{2});
        if (it->secured && password != "geheim123") {
            throw NetworkError(
                std::format("Verbindung mit „{}“ fehlgeschlagen – Passwort prüfen", ssid));
        }
        connected_ = ssid;
        known_.insert(ssid);
    }

    void forget(const std::string& ssid) override {
        if (known_.erase(ssid) == 0) {
            throw NetworkError(std::format("Kein gespeichertes Profil für „{}“", ssid));
        }
        if (connected_ == ssid) {
            connected_.clear();
        }
    }

private:
    struct Entry {
        std::string ssid;
        int signal;
        bool secured;
    };
    static inline const std::vector<Entry> kNetworks{
        {"FRITZ!Box 7590", 82, true}, {"Werkstatt", 64, true},    {"Gast", 41, false},
        {"Nachbar-WLAN", 23, true},   {"Firma-802.1X", 15, true},
    };

    static int signalOf(const std::string& ssid) {
        const auto it = std::ranges::find(kNetworks, ssid, &Entry::ssid);
        return it != kNetworks.end() ? it->signal : 0;
    }

    std::string connected_;
    std::set<std::string> known_;
};

}  // namespace

std::unique_ptr<Network> createMockNetwork() {
    return std::make_unique<MockNetwork>();
}

}  // namespace destillator::sys
