#pragma once

#include <filesystem>
#include <optional>
#include <stdexcept>
#include <string>
#include <toml++/toml.hpp>
#include <vector>

namespace destillator {

/// Statische Konfiguration (Hardware, Server, Speicher) aus einer TOML-Datei.
/// Alles, was zur Laufzeit über UI/App geändert wird (Regeln, Namen, Relais-Modi),
/// liegt in der Datenbank.
struct ServerConfig {
    std::string host = "127.0.0.1";
    int port = 8080;
    std::filesystem::path webRoot = "/usr/share/destillator/web";
    int threads = 2;
};

struct AuthConfig {
    bool enabled = true;
};

struct StorageConfig {
    std::filesystem::path path = "/var/lib/destillator/destillator.db";
    double flushIntervalS = 10.0;
    double rawIntervalS = 5.0;  ///< Abtastabstand der gespeicherten Rohdaten je Kanal
    int rawRetentionDays = 7;
    int aggregateRetentionDays = 365;
};

struct HalConfig {
    enum class Backend { Hardware, Mock };
    Backend backend = Backend::Hardware;
    std::string gpioChip = "/dev/gpiochip0";
    std::string spiDevice = "/dev/spidev0.0";
    unsigned spiSpeedHz = 1'000'000;
    std::string i2cDevice = "/dev/i2c-1";
};

struct SensorConfig {
    std::string id;
    std::string name;
    std::string driver;
    double intervalS = 1.0;
    int faultAfter = 3;
    toml::table options;
};

struct RelayConfig {
    std::string id;
    std::string name;
    unsigned pin = 0;
    bool activeHigh = true;
    bool safeState = false;
};

struct NtfyConfig {
    bool enabled = false;
    std::string server = "https://ntfy.sh";
    std::string topic;
    std::string token;  ///< optional, aus Umgebungsvariable DESTILLATOR_NTFY_TOKEN
};

struct NotifyConfig {
    NtfyConfig ntfy;
    double renotifyCooldownS = 300.0;
};

/// WLAN-Einrichtung über einen Hotspot, solange keine WLAN-Verbindung besteht.
struct NetworkConfig {
    bool apFallback = true;
    std::string apSsid;      ///< leer = „Destillator-XXXX“ aus der Maschinen-ID
    std::string apPassword;  ///< aus Umgebungsvariable DESTILLATOR_AP_PASSWORD
    double apDelayS = 60.0;
    int setupPort = 80;  ///< Einrichtungsseite im Hotspot (nur auf 10.42.0.1 erreichbar)
};

struct AppConfig {
    ServerConfig server;
    AuthConfig auth;
    StorageConfig storage;
    HalConfig hal;
    NotifyConfig notify;
    NetworkConfig network;
    std::vector<SensorConfig> sensors;
    std::vector<RelayConfig> relays;
};

class ConfigError : public std::runtime_error {
public:
    using std::runtime_error::runtime_error;
};

inline const std::filesystem::path kDefaultConfigPath = "/etc/destillator/config.toml";

/// Lädt und validiert die Konfiguration. Umgebungsvariablen:
/// DESTILLATOR_HAL=mock|hardware, DESTILLATOR_NTFY_TOKEN=<token>,
/// DESTILLATOR_AP_PASSWORD=<hotspot-passwort>.
AppConfig loadConfig(const std::filesystem::path& path);
AppConfig parseConfig(std::string_view tomlText);

}  // namespace destillator
