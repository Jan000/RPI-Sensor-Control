#include "core/config.hpp"

#include <cstdlib>
#include <format>
#include <fstream>
#include <regex>
#include <set>
#include <sstream>

namespace destillator {
namespace {

template <typename T>
T get(const toml::table& t, std::string_view key, T fallback) {
    if (const auto* node = t.get(key)) {
        if (auto v = node->value<T>()) {
            return *v;
        }
        throw ConfigError(std::format("'{}': falscher Datentyp", key));
    }
    return fallback;
}

template <typename T>
T require(const toml::table& t, std::string_view key, std::string_view context) {
    const auto* node = t.get(key);
    if (node == nullptr) {
        throw ConfigError(std::format("{}: '{}' fehlt", context, key));
    }
    auto v = node->value<T>();
    if (!v) {
        throw ConfigError(std::format("{}: '{}' hat falschen Datentyp", context, key));
    }
    return *v;
}

const toml::table& sub(const toml::table& t, std::string_view key) {
    static const toml::table kEmpty;
    const auto* node = t.get_as<toml::table>(key);
    return node != nullptr ? *node : kEmpty;
}

void validateId(const std::string& id, std::string_view context) {
    static const std::regex kPattern{"^[a-z][a-z0-9_]{0,31}$"};
    if (!std::regex_match(id, kPattern)) {
        throw ConfigError(
            std::format("{}: ID '{}' ungültig (erlaubt: a-z, 0-9, _; max. 32)", context, id));
    }
}

SensorConfig parseSensor(const toml::table& t) {
    SensorConfig s;
    s.id = require<std::string>(t, "id", "sensors");
    validateId(s.id, "sensors");
    const auto ctx = std::format("sensors[{}]", s.id);
    s.name = require<std::string>(t, "name", ctx);
    s.driver = require<std::string>(t, "driver", ctx);
    s.intervalS = get(t, "interval_s", s.intervalS);
    s.faultAfter = static_cast<int>(get<int64_t>(t, "fault_after", s.faultAfter));
    s.options = sub(t, "options");
    if (s.intervalS < 0.2) {
        throw ConfigError(std::format("{}: interval_s muss >= 0.2 sein", ctx));
    }
    if (s.faultAfter < 1) {
        throw ConfigError(std::format("{}: fault_after muss >= 1 sein", ctx));
    }
    return s;
}

RelayConfig parseRelay(const toml::table& t) {
    RelayConfig r;
    r.id = require<std::string>(t, "id", "relays");
    validateId(r.id, "relays");
    const auto ctx = std::format("relays[{}]", r.id);
    r.name = require<std::string>(t, "name", ctx);
    const auto pin = require<int64_t>(t, "pin", ctx);
    if (pin < 0 || pin > 27) {
        throw ConfigError(std::format("{}: pin muss zwischen 0 und 27 liegen", ctx));
    }
    r.pin = static_cast<unsigned>(pin);
    r.activeHigh = get(t, "active_high", r.activeHigh);
    r.safeState = get(t, "safe_state", r.safeState);
    return r;
}

template <typename Item, typename Parse>
std::vector<Item> parseArray(const toml::table& root, std::string_view key, Parse parse) {
    std::vector<Item> out;
    if (const auto* arr = root.get_as<toml::array>(key)) {
        for (const auto& node : *arr) {
            const auto* t = node.as_table();
            if (t == nullptr) {
                throw ConfigError(std::format("'{}' muss eine Tabelle sein ([[{}]])", key, key));
            }
            out.push_back(parse(*t));
        }
    }
    return out;
}

void validate(const AppConfig& c) {
    std::set<std::string> ids;
    for (const auto& s : c.sensors) {
        if (!ids.insert(s.id).second) {
            throw ConfigError(std::format("Sensor-ID '{}' doppelt", s.id));
        }
    }
    ids.clear();
    std::set<unsigned> pins;
    for (const auto& r : c.relays) {
        if (!ids.insert(r.id).second) {
            throw ConfigError(std::format("Relais-ID '{}' doppelt", r.id));
        }
        if (!pins.insert(r.pin).second) {
            throw ConfigError(std::format("GPIO{} mehrfach als Relais verwendet", r.pin));
        }
    }
    if (c.server.port < 1 || c.server.port > 65535) {
        throw ConfigError("server.port ungültig");
    }
    if (c.storage.flushIntervalS <= 0 || c.storage.rawIntervalS < 0) {
        throw ConfigError("storage: Intervalle müssen positiv sein");
    }
    if (c.storage.rawRetentionDays < 1 || c.storage.aggregateRetentionDays < 1) {
        throw ConfigError("storage: Aufbewahrungsdauer muss >= 1 Tag sein");
    }
    if (c.network.apSsid.size() > 32) {
        throw ConfigError("network.ap_ssid darf höchstens 32 Zeichen lang sein");
    }
    if (c.network.apDelayS < 10) {
        throw ConfigError("network.ap_delay_s muss >= 10 sein");
    }
    if (c.network.setupPort < 1 || c.network.setupPort > 65535 ||
        c.network.setupPort == c.server.port) {
        throw ConfigError("network.setup_port ungültig (muss sich von server.port unterscheiden)");
    }
    if (c.notify.ntfy.enabled && c.notify.ntfy.topic.empty()) {
        throw ConfigError("notify.ntfy.topic ist erforderlich, wenn ntfy aktiviert ist");
    }
}

}  // namespace

AppConfig parseConfig(std::string_view tomlText) {
    toml::table root;
    try {
        root = toml::parse(tomlText);
    } catch (const toml::parse_error& e) {
        throw ConfigError(std::format("TOML-Syntaxfehler: {}", e.description()));
    }

    AppConfig c;
    const auto& server = sub(root, "server");
    c.server.host = get(server, "host", c.server.host);
    c.server.port = static_cast<int>(get<int64_t>(server, "port", c.server.port));
    c.server.webRoot = get(server, "web_root", c.server.webRoot.string());
    c.server.threads = static_cast<int>(get<int64_t>(server, "threads", c.server.threads));

    c.auth.enabled = get(sub(root, "auth"), "enabled", c.auth.enabled);

    const auto& storage = sub(root, "storage");
    c.storage.path = get(storage, "path", c.storage.path.string());
    c.storage.flushIntervalS = get(storage, "flush_interval_s", c.storage.flushIntervalS);
    c.storage.rawIntervalS = get(storage, "raw_interval_s", c.storage.rawIntervalS);
    c.storage.rawRetentionDays =
        static_cast<int>(get<int64_t>(storage, "raw_retention_days", c.storage.rawRetentionDays));
    c.storage.aggregateRetentionDays = static_cast<int>(
        get<int64_t>(storage, "aggregate_retention_days", c.storage.aggregateRetentionDays));

    const auto& hal = sub(root, "hal");
    const auto backend = get<std::string>(hal, "backend", "hardware");
    if (backend == "mock") {
        c.hal.backend = HalConfig::Backend::Mock;
    } else if (backend != "hardware") {
        throw ConfigError("hal.backend muss 'hardware' oder 'mock' sein");
    }
    c.hal.gpioChip = get(hal, "gpio_chip", c.hal.gpioChip);
    c.hal.spiDevice = get(hal, "spi_device", c.hal.spiDevice);
    c.hal.spiSpeedHz = static_cast<unsigned>(get<int64_t>(hal, "spi_speed_hz", c.hal.spiSpeedHz));
    c.hal.i2cDevice = get(hal, "i2c_device", c.hal.i2cDevice);

    const auto& notify = sub(root, "notify");
    c.notify.renotifyCooldownS = get(notify, "renotify_cooldown_s", c.notify.renotifyCooldownS);
    const auto& ntfy = sub(notify, "ntfy");
    c.notify.ntfy.enabled = get(ntfy, "enabled", c.notify.ntfy.enabled);
    c.notify.ntfy.server = get(ntfy, "server", c.notify.ntfy.server);
    c.notify.ntfy.topic = get(ntfy, "topic", c.notify.ntfy.topic);

    const auto& network = sub(root, "network");
    c.network.apFallback = get(network, "ap_fallback", c.network.apFallback);
    c.network.apSsid = get(network, "ap_ssid", c.network.apSsid);
    c.network.apDelayS = get(network, "ap_delay_s", c.network.apDelayS);
    c.network.setupPort =
        static_cast<int>(get<int64_t>(network, "setup_port", c.network.setupPort));

    c.sensors = parseArray<SensorConfig>(root, "sensors", parseSensor);
    c.relays = parseArray<RelayConfig>(root, "relays", parseRelay);

    if (const char* env = std::getenv("DESTILLATOR_HAL")) {
        c.hal.backend = std::string_view{env} == "mock" ? HalConfig::Backend::Mock
                                                        : HalConfig::Backend::Hardware;
    }
    if (const char* env = std::getenv("DESTILLATOR_NTFY_TOKEN")) {
        c.notify.ntfy.token = env;
    }
    if (const char* env = std::getenv("DESTILLATOR_AP_PASSWORD")) {
        c.network.apPassword = env;
    }

    validate(c);
    return c;
}

AppConfig loadConfig(const std::filesystem::path& path) {
    std::ifstream in{path};
    if (!in) {
        throw ConfigError(std::format("{}: Datei nicht lesbar", path.string()));
    }
    std::ostringstream text;
    text << in.rdbuf();
    try {
        return parseConfig(text.str());
    } catch (const ConfigError& e) {
        throw ConfigError(std::format("{}: {}", path.string(), e.what()));
    }
}

}  // namespace destillator
