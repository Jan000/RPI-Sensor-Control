// NetworkManager-Anbindung über sd-bus.
// API-Referenz: https://networkmanager.dev/docs/api/latest/spec.html

#include <arpa/inet.h>
#include <ifaddrs.h>
#include <netinet/in.h>
#include <spdlog/spdlog.h>
#include <systemd/sd-bus.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstring>
#include <format>
#include <functional>
#include <map>
#include <optional>
#include <thread>

#include "system/network.hpp"

namespace destillator::sys {
namespace {

constexpr const char* kNm = "org.freedesktop.NetworkManager";
constexpr const char* kNmPath = "/org/freedesktop/NetworkManager";
constexpr const char* kDeviceIface = "org.freedesktop.NetworkManager.Device";
constexpr const char* kWirelessIface = "org.freedesktop.NetworkManager.Device.Wireless";
constexpr const char* kApIface = "org.freedesktop.NetworkManager.AccessPoint";
constexpr const char* kSettingsPath = "/org/freedesktop/NetworkManager/Settings";
constexpr const char* kSettingsIface = "org.freedesktop.NetworkManager.Settings";
constexpr const char* kConnectionIface = "org.freedesktop.NetworkManager.Settings.Connection";
constexpr const char* kActiveIface = "org.freedesktop.NetworkManager.Connection.Active";

// NMDeviceType / NMDeviceState / NMActiveConnectionState
constexpr std::uint32_t kTypeEthernet = 1;
constexpr std::uint32_t kTypeWifi = 2;
constexpr std::uint32_t kDeviceActivated = 100;
constexpr std::uint32_t kActiveActivated = 2;
constexpr std::uint32_t kActiveDeactivated = 4;
// NM80211ApFlags / NM80211ApSecurityFlags
constexpr std::uint32_t kApPrivacy = 0x1;
constexpr std::uint32_t kKeyMgmtPsk = 0x100;
constexpr std::uint32_t kKeyMgmtSae = 0x400;

constexpr auto kConnectTimeout = std::chrono::seconds{45};
constexpr auto kScanTimeout = std::chrono::seconds{10};
constexpr auto kPollInterval = std::chrono::milliseconds{250};

struct BusDeleter {
    void operator()(sd_bus* b) const { sd_bus_flush_close_unref(b); }
};
struct MessageDeleter {
    void operator()(sd_bus_message* m) const { sd_bus_message_unref(m); }
};
using BusPtr = std::unique_ptr<sd_bus, BusDeleter>;
using MessagePtr = std::unique_ptr<sd_bus_message, MessageDeleter>;

/// RAII für sd_bus_error.
class BusError {
public:
    BusError() = default;
    ~BusError() { sd_bus_error_free(&error_); }
    BusError(const BusError&) = delete;
    BusError& operator=(const BusError&) = delete;
    BusError(BusError&&) = delete;
    BusError& operator=(BusError&&) = delete;

    sd_bus_error* get() { return &error_; }
    [[nodiscard]] std::string text(int r) const {
        return error_.message != nullptr ? error_.message : std::strerror(-r);
    }

private:
    sd_bus_error error_ = SD_BUS_ERROR_NULL;
};

void check(int r, std::string_view what) {
    if (r < 0) {
        throw NetworkError(std::format("{}: {}", what, std::strerror(-r)));
    }
}

/// Schlüsselverwaltung, die NetworkManager für einen Access Point verwenden soll.
struct Security {
    bool secured = false;
    bool supported = true;
    std::string keyMgmt;  // "wpa-psk", "sae" oder leer (offen)
};

Security securityOf(std::uint32_t flags, std::uint32_t wpa, std::uint32_t rsn) {
    const auto mgmt = wpa | rsn;
    Security s;
    s.secured = (flags & kApPrivacy) != 0 || mgmt != 0;
    if (!s.secured) {
        return s;
    }
    if ((mgmt & kKeyMgmtPsk) != 0) {
        s.keyMgmt = "wpa-psk";
    } else if ((mgmt & kKeyMgmtSae) != 0) {
        s.keyMgmt = "sae";
    } else {
        // WEP oder WPA-Enterprise (802.1X) werden nicht unterstützt.
        s.supported = false;
    }
    return s;
}

std::string ipv4Of(const std::string& interface) {
    ifaddrs* list = nullptr;
    if (::getifaddrs(&list) != 0) {
        return {};
    }
    std::string ip;
    for (const auto* a = list; a != nullptr; a = a->ifa_next) {
        if (a->ifa_addr != nullptr && a->ifa_addr->sa_family == AF_INET &&
            interface == a->ifa_name) {
            std::array<char, INET_ADDRSTRLEN> buf{};
            // Kopieren statt casten: sockaddr hat auf ARM geringeres Alignment als sockaddr_in.
            sockaddr_in in{};
            std::memcpy(&in, a->ifa_addr, sizeof(in));
            ::inet_ntop(AF_INET, &in.sin_addr, buf.data(), buf.size());
            ip = buf.data();
            break;
        }
    }
    ::freeifaddrs(list);
    return ip;
}

class NetworkManagerClient final : public Network {
public:
    NetworkStatus status() override {
        NetworkStatus s;
        for (const auto& dev : devices()) {
            const auto type = propU(dev, kDeviceIface, "DeviceType");
            if (type != kTypeWifi && type != kTypeEthernet) {
                continue;
            }
            const bool up = propU(dev, kDeviceIface, "State") == kDeviceActivated;
            const auto ifname = propS(dev, kDeviceIface, "Interface");
            if (type == kTypeWifi) {
                s.wifiAvailable = true;
                if (up && isAccessPoint(dev)) {
                    s.apActive = true;
                } else if (up && !s.wifiConnected) {
                    s.wifiConnected = true;
                    s.wifiIp = ipv4Of(ifname);
                    const auto ap = propO(dev, kWirelessIface, "ActiveAccessPoint");
                    if (ap != "/") {
                        s.wifiSsid = ssidOf(ap);
                        s.wifiSignal = propY(ap, kApIface, "Strength");
                    }
                }
            } else if (up && !s.ethernetConnected) {
                s.ethernetConnected = true;
                s.ethernetIp = ipv4Of(ifname);
            }
        }
        return s;
    }

    std::vector<WifiNetwork> networks(bool rescan) override {
        const auto dev = wifiDevice();
        if (rescan) {
            requestScan(dev);
        }
        const auto active = propO(dev, kWirelessIface, "ActiveAccessPoint");
        const auto known = knownConnections();
        std::map<std::string, WifiNetwork> bySsid;
        for (const auto& ap : propAo(dev, kWirelessIface, "AccessPoints")) {
            try {
                WifiNetwork n;
                n.ssid = ssidOf(ap);
                if (n.ssid.empty()) {
                    continue;  // verborgenes Netz
                }
                n.signal = propY(ap, kApIface, "Strength");
                const auto sec =
                    securityOf(propU(ap, kApIface, "Flags"), propU(ap, kApIface, "WpaFlags"),
                               propU(ap, kApIface, "RsnFlags"));
                n.secured = sec.secured;
                n.supported = sec.supported;
                n.active = ap == active;
                n.known = known.contains(n.ssid);
                auto [it, inserted] = bySsid.try_emplace(n.ssid, n);
                if (!inserted) {  // mehrere Access Points mit gleicher SSID
                    it->second.signal = std::max(it->second.signal, n.signal);
                    it->second.active = it->second.active || n.active;
                }
            } catch (const NetworkError&) {
                // Access Point ist während des Lesens verschwunden
            }
        }
        std::vector<WifiNetwork> out;
        out.reserve(bySsid.size());
        for (auto& [ssid, n] : bySsid) {
            out.push_back(std::move(n));
        }
        std::ranges::sort(out, [](const auto& a, const auto& b) {
            return a.active != b.active ? a.active : a.signal > b.signal;
        });
        return out;
    }

    void connect(const std::string& ssid, const std::string& password) override {
        const auto dev = wifiDevice();
        std::string apPath;
        Security sec;
        int best = -1;
        for (const auto& ap : propAo(dev, kWirelessIface, "AccessPoints")) {
            if (ssidOf(ap) != ssid) {
                continue;
            }
            const int strength = propY(ap, kApIface, "Strength");
            if (strength > best) {
                best = strength;
                apPath = ap;
                sec = securityOf(propU(ap, kApIface, "Flags"), propU(ap, kApIface, "WpaFlags"),
                                 propU(ap, kApIface, "RsnFlags"));
            }
        }
        if (apPath.empty()) {
            throw NetworkError(std::format("Netz „{}“ nicht in Reichweite", ssid));
        }
        if (!sec.supported) {
            throw NetworkError(
                "Dieses Netz verwendet ein nicht unterstütztes Verfahren (WEP/Enterprise)");
        }
        if (sec.secured && (password.size() < 8 || password.size() > 63)) {
            throw NetworkError("Das WLAN-Passwort muss 8 bis 63 Zeichen lang sein");
        }

        // Altes Profil ersetzen (z.B. bei geändertem Passwort).
        for (const auto& path : knownConnections()[ssid]) {
            deleteConnection(path);
        }

        const auto [settings, activePath] = addAndActivate(
            [&](sd_bus_message* m) {
                group(m, "connection", [&] {
                    entryString(m, "id", ssid);
                    entryString(m, "type", "802-11-wireless");
                    entryBool(m, "autoconnect", true);
                });
                group(m, "802-11-wireless", [&] {
                    entryBytes(m, "ssid", ssid);
                    entryString(m, "mode", "infrastructure");
                });
                if (sec.secured) {
                    group(m, "802-11-wireless-security", [&] {
                        entryString(m, "key-mgmt", sec.keyMgmt);
                        entryString(m, "psk", password);
                    });
                }
            },
            dev, apPath);
        spdlog::info("WLAN: verbinde mit „{}“ …", ssid);

        if (!waitActivated(activePath)) {
            deleteConnection(settings);
            spdlog::warn("WLAN: Verbindung mit „{}“ fehlgeschlagen", ssid);
            throw NetworkError(
                sec.secured
                    ? std::format("Verbindung mit „{}“ fehlgeschlagen – Passwort prüfen", ssid)
                    : std::format("Verbindung mit „{}“ fehlgeschlagen", ssid));
        }
        spdlog::info("WLAN: verbunden mit „{}“", ssid);
    }

    void forget(const std::string& ssid) override {
        auto known = knownConnections();
        const auto it = known.find(ssid);
        if (it == known.end()) {
            throw NetworkError(std::format("Kein gespeichertes Profil für „{}“", ssid));
        }
        for (const auto& path : it->second) {
            deleteConnection(path);
        }
        spdlog::info("WLAN: Profil „{}“ gelöscht", ssid);
    }

    bool hasKnownNetworks() override { return !knownConnections().empty(); }

    void startAccessPoint(const AccessPointConfig& config) override {
        if (config.password.size() < 8 || config.password.size() > 63) {
            throw NetworkError("Hotspot-Passwort muss 8 bis 63 Zeichen lang sein");
        }
        const auto dev = wifiDevice();
        stopAccessPoint();
        const auto [settings, activePath] = addAndActivate(
            [&](sd_bus_message* m) {
                group(m, "connection", [&] {
                    entryString(m, "id", kAccessPointProfile);
                    entryString(m, "type", "802-11-wireless");
                    entryBool(m, "autoconnect", false);
                });
                group(m, "802-11-wireless", [&] {
                    entryBytes(m, "ssid", config.ssid);
                    entryString(m, "mode", "ap");
                    entryString(m, "band", "bg");  // 2,4 GHz: von allen Handys erreichbar
                });
                group(m, "802-11-wireless-security", [&] {
                    entryString(m, "key-mgmt", "wpa-psk");
                    entryString(m, "psk", config.password);
                    entryStrings(m, "proto", {"rsn"});
                    entryStrings(m, "pairwise", {"ccmp"});
                    entryStrings(m, "group", {"ccmp"});
                });
                // „shared“: NetworkManager vergibt per DHCP Adressen (Pi = 10.42.0.1)
                group(m, "ipv4", [&] { entryString(m, "method", "shared"); });
                group(m, "ipv6", [&] { entryString(m, "method", "disabled"); });
            },
            dev, "/");
        if (!waitActivated(activePath)) {
            deleteConnection(settings);
            throw NetworkError("Hotspot konnte nicht gestartet werden");
        }
        spdlog::info("WLAN: Einrichtungs-Hotspot „{}“ aktiv", config.ssid);
    }

    void stopAccessPoint() override {
        bool stopped = false;
        for (const auto& profile : profiles()) {
            if (profile.id == kAccessPointProfile) {
                deleteConnection(profile.path);
                stopped = true;
            }
        }
        if (stopped) {
            spdlog::info("WLAN: Einrichtungs-Hotspot beendet");
        }
    }

private:
    sd_bus* bus() {
        if (!bus_ || sd_bus_is_open(bus_.get()) <= 0) {
            sd_bus* raw = nullptr;
            check(sd_bus_open_system(&raw), "System-Bus nicht erreichbar");
            bus_.reset(raw);
        }
        return bus_.get();
    }

    MessagePtr getProperty(const std::string& path, const char* iface, const char* name,
                           const char* type) {
        BusError err;
        sd_bus_message* reply = nullptr;
        const int r =
            sd_bus_get_property(bus(), kNm, path.c_str(), iface, name, err.get(), &reply, type);
        if (r < 0) {
            throw NetworkError(std::format("NetworkManager ({}): {}", name, err.text(r)));
        }
        return MessagePtr{reply};
    }

    std::uint32_t propU(const std::string& path, const char* iface, const char* name) {
        auto m = getProperty(path, iface, name, "u");
        std::uint32_t v = 0;
        check(sd_bus_message_read_basic(m.get(), 'u', &v), name);
        return v;
    }

    int propY(const std::string& path, const char* iface, const char* name) {
        auto m = getProperty(path, iface, name, "y");
        std::uint8_t v = 0;
        check(sd_bus_message_read_basic(m.get(), 'y', &v), name);
        return v;
    }

    std::int64_t propX(const std::string& path, const char* iface, const char* name) {
        auto m = getProperty(path, iface, name, "x");
        std::int64_t v = 0;
        check(sd_bus_message_read_basic(m.get(), 'x', &v), name);
        return v;
    }

    std::string readString(sd_bus_message* m, char type, const char* name) {
        const char* v = nullptr;
        check(sd_bus_message_read_basic(m, type, static_cast<void*>(&v)), name);
        return v != nullptr ? v : "";
    }

    std::string propS(const std::string& path, const char* iface, const char* name) {
        auto m = getProperty(path, iface, name, "s");
        return readString(m.get(), 's', name);
    }

    std::string propO(const std::string& path, const char* iface, const char* name) {
        auto m = getProperty(path, iface, name, "o");
        return readString(m.get(), 'o', name);
    }

    std::vector<std::string> readObjectPaths(sd_bus_message* m) {
        std::vector<std::string> out;
        check(sd_bus_message_enter_container(m, 'a', "o"), "ao");
        const char* path = nullptr;
        int r = 0;
        while ((r = sd_bus_message_read_basic(m, 'o', static_cast<void*>(&path))) > 0) {
            out.emplace_back(path);
        }
        check(r, "ao");
        check(sd_bus_message_exit_container(m), "ao");
        return out;
    }

    std::vector<std::string> propAo(const std::string& path, const char* iface, const char* name) {
        auto m = getProperty(path, iface, name, "ao");
        return readObjectPaths(m.get());
    }

    std::string ssidOf(const std::string& ap) {
        auto m = getProperty(ap, kApIface, "Ssid", "ay");
        const void* data = nullptr;
        std::size_t size = 0;
        check(sd_bus_message_read_array(m.get(), 'y', &data, &size), "Ssid");
        return {static_cast<const char*>(data), size};
    }

    MessagePtr call(const char* path, const char* iface, const char* method,
                    const char* types = nullptr) {
        BusError err;
        sd_bus_message* reply = nullptr;
        const int r = sd_bus_call_method(bus(), kNm, path, iface, method, err.get(), &reply, types);
        if (r < 0) {
            throw NetworkError(std::format("NetworkManager ({}): {}", method, err.text(r)));
        }
        return MessagePtr{reply};
    }

    std::vector<std::string> devices() {
        auto m = call(kNmPath, kNm, "GetDevices");
        return readObjectPaths(m.get());
    }

    std::string wifiDevice() {
        for (const auto& dev : devices()) {
            if (propU(dev, kDeviceIface, "DeviceType") == kTypeWifi) {
                return dev;
            }
        }
        throw NoWifiAdapter{};
    }

    void requestScan(const std::string& dev) {
        const auto before = propX(dev, kWirelessIface, "LastScan");
        BusError err;
        const int r = sd_bus_call_method(bus(), kNm, dev.c_str(), kWirelessIface, "RequestScan",
                                         err.get(), nullptr, "a{sv}", 0);
        if (r < 0) {
            // z.B. "Scanning not allowed immediately following previous scan" – vorhandene
            // Ergebnisse sind dann aktuell genug.
            spdlog::debug("WLAN-Suche nicht gestartet: {}", err.text(r));
            return;
        }
        const auto deadline = std::chrono::steady_clock::now() + kScanTimeout;
        while (std::chrono::steady_clock::now() < deadline &&
               propX(dev, kWirelessIface, "LastScan") == before) {
            std::this_thread::sleep_for(kPollInterval);
        }
    }

    struct Profile {
        std::string path;
        std::string id;
        std::optional<std::string> ssid;  ///< nur bei WLAN-Profilen
        std::string mode;                 ///< "infrastructure", "ap", …
    };

    std::vector<Profile> profiles() {
        std::vector<Profile> out;
        auto list = call(kSettingsPath, kSettingsIface, "ListConnections");
        for (const auto& path : readObjectPaths(list.get())) {
            try {
                auto m = call(path.c_str(), kConnectionIface, "GetSettings");
                auto profile = parseSettings(m.get());
                profile.path = path;
                out.push_back(std::move(profile));
            } catch (const NetworkError&) {
                // Profil nicht lesbar – ignorieren
            }
        }
        return out;
    }

    /// SSID → Pfade der gespeicherten WLAN-Client-Profile (ohne Hotspot).
    std::map<std::string, std::vector<std::string>> knownConnections() {
        std::map<std::string, std::vector<std::string>> out;
        for (const auto& p : profiles()) {
            if (p.ssid && p.mode != "ap" && p.id != kAccessPointProfile) {
                out[*p.ssid].push_back(p.path);
            }
        }
        return out;
    }

    /// Liest a{sa{sv}}: connection.id, 802-11-wireless.ssid und .mode.
    Profile parseSettings(sd_bus_message* m) {
        Profile profile;
        check(sd_bus_message_enter_container(m, 'a', "{sa{sv}}"), "settings");
        while (sd_bus_message_enter_container(m, 'e', "sa{sv}") > 0) {
            const auto group = readString(m, 's', "group");
            check(sd_bus_message_enter_container(m, 'a', "{sv}"), "group");
            while (sd_bus_message_enter_container(m, 'e', "sv") > 0) {
                const auto key = readString(m, 's', "key");
                if (group == "802-11-wireless" && key == "ssid") {
                    check(sd_bus_message_enter_container(m, 'v', "ay"), "ssid");
                    const void* data = nullptr;
                    std::size_t size = 0;
                    check(sd_bus_message_read_array(m, 'y', &data, &size), "ssid");
                    profile.ssid = std::string{static_cast<const char*>(data), size};
                    check(sd_bus_message_exit_container(m), "ssid");
                } else if ((group == "802-11-wireless" && key == "mode") ||
                           (group == "connection" && key == "id")) {
                    check(sd_bus_message_enter_container(m, 'v', "s"), "value");
                    (key == "mode" ? profile.mode : profile.id) = readString(m, 's', "value");
                    check(sd_bus_message_exit_container(m), "value");
                } else {
                    check(sd_bus_message_skip(m, "v"), "skip");
                }
                check(sd_bus_message_exit_container(m), "entry");
            }
            check(sd_bus_message_exit_container(m), "group");
            check(sd_bus_message_exit_container(m), "group entry");
        }
        check(sd_bus_message_exit_container(m), "settings");
        return profile;
    }

    bool isAccessPoint(const std::string& dev) {
        const auto active = propO(dev, kDeviceIface, "ActiveConnection");
        return active != "/" && propS(active, kActiveIface, "Id") == kAccessPointProfile;
    }

    /// Wartet, bis eine Aktivierung abgeschlossen ist; false bei Fehlschlag/Zeitüberschreitung.
    bool waitActivated(const std::string& activePath) {
        const auto deadline = std::chrono::steady_clock::now() + kConnectTimeout;
        while (std::chrono::steady_clock::now() < deadline) {
            std::uint32_t state = 0;
            try {
                state = propU(activePath, kActiveIface, "State");
            } catch (const NetworkError&) {
                return false;  // Objekt entfernt → Aktivierung gescheitert
            }
            if (state == kActiveActivated) {
                return true;
            }
            if (state == kActiveDeactivated) {
                return false;
            }
            std::this_thread::sleep_for(kPollInterval);
        }
        return false;
    }

    void deleteConnection(const std::string& path) {
        try {
            call(path.c_str(), kConnectionIface, "Delete");
        } catch (const NetworkError& e) {
            spdlog::warn("WLAN-Profil {} nicht gelöscht: {}", path, e.what());
        }
    }

    // --- Aufbau von a{sa{sv}} ---------------------------------------------------------

    static void group(sd_bus_message* m, const char* name, const std::function<void()>& entries) {
        check(sd_bus_message_open_container(m, 'e', "sa{sv}"), "group");
        check(sd_bus_message_append(m, "s", name), "group");
        check(sd_bus_message_open_container(m, 'a', "{sv}"), "group");
        entries();
        check(sd_bus_message_close_container(m), "group");
        check(sd_bus_message_close_container(m), "group");
    }

    static void entryString(sd_bus_message* m, const char* key, const std::string& value) {
        check(sd_bus_message_open_container(m, 'e', "sv"), key);
        check(sd_bus_message_append(m, "s", key), key);
        check(sd_bus_message_append(m, "v", "s", value.c_str()), key);
        check(sd_bus_message_close_container(m), key);
    }

    static void entryBool(sd_bus_message* m, const char* key, bool value) {
        check(sd_bus_message_open_container(m, 'e', "sv"), key);
        check(sd_bus_message_append(m, "s", key), key);
        check(sd_bus_message_append(m, "v", "b", static_cast<int>(value)), key);
        check(sd_bus_message_close_container(m), key);
    }

    static void entryStrings(sd_bus_message* m, const char* key,
                             std::initializer_list<const char*> values) {
        check(sd_bus_message_open_container(m, 'e', "sv"), key);
        check(sd_bus_message_append(m, "s", key), key);
        check(sd_bus_message_open_container(m, 'v', "as"), key);
        check(sd_bus_message_open_container(m, 'a', "s"), key);
        for (const auto* v : values) {
            check(sd_bus_message_append(m, "s", v), key);
        }
        check(sd_bus_message_close_container(m), key);
        check(sd_bus_message_close_container(m), key);
        check(sd_bus_message_close_container(m), key);
    }

    static void entryBytes(sd_bus_message* m, const char* key, const std::string& value) {
        check(sd_bus_message_open_container(m, 'e', "sv"), key);
        check(sd_bus_message_append(m, "s", key), key);
        check(sd_bus_message_open_container(m, 'v', "ay"), key);
        check(sd_bus_message_append_array(m, 'y', value.data(), value.size()), key);
        check(sd_bus_message_close_container(m), key);
        check(sd_bus_message_close_container(m), key);
    }

    /// Legt ein Profil an und aktiviert es. ``groups`` schreibt die Einstellungsgruppen.
    /// Liefert (Profil-Pfad, Pfad der aktiven Verbindung).
    std::pair<std::string, std::string> addAndActivate(
        const std::function<void(sd_bus_message*)>& groups, const std::string& dev,
        const std::string& specificObject) {
        sd_bus_message* raw = nullptr;
        check(sd_bus_message_new_method_call(bus(), &raw, kNm, kNmPath, kNm,
                                             "AddAndActivateConnection"),
              "AddAndActivateConnection");
        const MessagePtr m{raw};
        check(sd_bus_message_open_container(raw, 'a', "{sa{sv}}"), "connection");
        groups(raw);
        check(sd_bus_message_close_container(raw), "connection");
        check(sd_bus_message_append(raw, "oo", dev.c_str(), specificObject.c_str()), "device");

        BusError err;
        sd_bus_message* reply = nullptr;
        const int r = sd_bus_call(bus(), raw, 0, err.get(), &reply);
        if (r < 0) {
            throw NetworkError(
                std::format("Verbindung konnte nicht gestartet werden: {}", err.text(r)));
        }
        const MessagePtr rep{reply};
        const char* settings = nullptr;
        const char* active = nullptr;
        check(sd_bus_message_read(reply, "oo", &settings, &active), "AddAndActivateConnection");
        return {settings, active};
    }

    BusPtr bus_;
};

}  // namespace

std::unique_ptr<Network> createNetworkManager() {
    return std::make_unique<NetworkManagerClient>();
}

}  // namespace destillator::sys
