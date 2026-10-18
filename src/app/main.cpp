#include <spdlog/spdlog.h>
#include <systemd/sd-daemon.h>

#include <CLI/CLI.hpp>
#include <iostream>
#include <thread>

#include "api/server.hpp"
#include "app/runtime.hpp"
#include "core/config.hpp"
#include "hal/hardware.hpp"
#include "storage/sqlite_store.hpp"

namespace {

using namespace destillator;

/// Meldet systemd die Betriebsbereitschaft und bedient den Watchdog, solange
/// Core-Executor und Sensor-Poller reagieren.
void setupSystemd(app::Runtime& rt) {
    sd_notify(0, "READY=1\nSTATUS=Läuft");
    std::uint64_t usec = 0;
    if (sd_watchdog_enabled(0, &usec) <= 0 || usec == 0) {
        return;
    }
    const auto interval = std::chrono::microseconds{usec / 2};
    spdlog::info("systemd-Watchdog aktiv ({} s)", usec / 1'000'000);
    rt.core().scheduleEvery(interval, [&rt, maxAge = std::chrono::microseconds{usec}] {
        // Läuft auf dem Core-Thread → beweist, dass dieser nicht hängt.
        if (rt.pollerAlive(maxAge)) {
            sd_notify(0, "WATCHDOG=1");
        } else {
            spdlog::error("Sensor-Poller reagiert nicht – Watchdog wird nicht bedient");
        }
    });
}

int run(const AppConfig& config) {
    app::Runtime runtime{config};
    runtime.start();
    api::Server server{runtime};
    server.run([&runtime] { setupSystemd(runtime); });
    sd_notify(0, "STOPPING=1");
    runtime.stop();
    return 0;
}

int diagSensors(const AppConfig& config) {
    hal::Hardware hw{config.hal};
    int failures = 0;
    for (const auto& s : config.sensors) {
        std::cout << s.id << " (" << s.driver << "): ";
        try {
            auto device = hw.createSensor(s);
            // MAX31865/BMP280 brauchen nach der Konfiguration kurz bis zur ersten Wandlung.
            std::this_thread::sleep_for(std::chrono::milliseconds{200});
            for (const auto& [q, v] : device->read()) {
                std::cout << toString(q) << "=" << v << " " << unitOf(q) << "  ";
            }
            std::cout << "OK\n";
        } catch (const std::exception& e) {
            std::cout << "FEHLER: " << e.what() << "\n";
            ++failures;
        }
    }
    return failures == 0 ? 0 : 1;
}

int diagRelay(const AppConfig& config, const std::string& id, const std::string& state) {
    const auto it = std::ranges::find(config.relays, id, &RelayConfig::id);
    if (it == config.relays.end()) {
        std::cerr << "Unbekanntes Relais '" << id << "'\n";
        return 2;
    }
    hal::Hardware hw{config.hal};
    auto relay = hw.createRelay(*it);
    relay->set(state == "on");
    std::cout << id << " (GPIO" << it->pin << ") " << (state == "on" ? "EIN" : "AUS")
              << " – Enter zum Zurücksetzen in den sicheren Zustand …";
    std::cin.get();
    relay->set(it->safeState);
    return 0;
}

/// Für ExecStopPost: Relais auch nach einem Absturz sicher abschalten.
int safeState(const AppConfig& config) {
    hal::Hardware hw{config.hal};
    int failures = 0;
    for (const auto& r : config.relays) {
        try {
            hw.createRelay(r)->set(r.safeState);
        } catch (const std::exception& e) {
            spdlog::error("Relais '{}': {}", r.id, e.what());
            ++failures;
        }
    }
    return failures == 0 ? 0 : 1;
}

}  // namespace

int main(int argc, char** argv) {
    spdlog::set_pattern("%^[%l]%$ %v");  // journald ergänzt den Zeitstempel

    CLI::App cli{"Destillator – Temperatur-Monitoring und -Steuerung"};
    cli.set_version_flag("--version", std::string{DESTILLATOR_VERSION});
    std::string configPath = kDefaultConfigPath.string();
    if (const char* env = std::getenv("DESTILLATOR_CONFIG")) {
        configPath = env;
    }
    cli.add_option("-c,--config", configPath, "Konfigurationsdatei")->capture_default_str();
    bool verbose = false;
    cli.add_flag("-v,--verbose", verbose, "Ausführliche Ausgabe");
    cli.require_subcommand(1);

    auto* runCmd = cli.add_subcommand("run", "Dienst starten");
    auto* checkCmd = cli.add_subcommand("check-config", "Konfiguration prüfen");
    auto* safeCmd = cli.add_subcommand("safe-state", "Alle Relais in den sicheren Zustand");

    auto* diagCmd = cli.add_subcommand("diag", "Hardware-Diagnose");
    diagCmd->require_subcommand(1);
    auto* diagSensorsCmd = diagCmd->add_subcommand("sensors", "Alle Sensoren einmal lesen");
    auto* diagRelayCmd = diagCmd->add_subcommand("relay", "Relais testweise schalten");
    std::string relayId;
    std::string relayState;
    diagRelayCmd->add_option("id", relayId, "Relais-ID")->required();
    diagRelayCmd->add_option("state", relayState, "on|off")
        ->required()
        ->check(CLI::IsMember({"on", "off"}));

    auto* tokenCmd = cli.add_subcommand("token", "Zugangs-Tokens verwalten");
    tokenCmd->require_subcommand(1);
    auto* tokenCreate = tokenCmd->add_subcommand("create", "Neues Token erzeugen");
    std::string tokenName;
    tokenCreate->add_option("name", tokenName, "Bezeichnung, z.B. 'Handy'")->required();
    auto* tokenList = tokenCmd->add_subcommand("list", "Tokens auflisten");
    auto* tokenRevoke = tokenCmd->add_subcommand("revoke", "Token widerrufen");
    std::int64_t tokenId = 0;
    tokenRevoke->add_option("id", tokenId, "Token-ID")->required();

    CLI11_PARSE(cli, argc, argv);
    spdlog::set_level(verbose ? spdlog::level::debug : spdlog::level::info);

    try {
        const auto config = loadConfig(configPath);
        if (*checkCmd) {
            std::cout << "Konfiguration OK: " << config.sensors.size() << " Sensor(en), "
                      << config.relays.size() << " Relais\n";
            return 0;
        }
        if (*runCmd) {
            return run(config);
        }
        if (*safeCmd) {
            return safeState(config);
        }
        if (*diagSensorsCmd) {
            return diagSensors(config);
        }
        if (*diagRelayCmd) {
            return diagRelay(config, relayId, relayState);
        }
        if (*tokenCmd) {
            storage::SqliteStore store{config.storage.path};
            if (*tokenCreate) {
                const auto [info, token] = store.createToken(tokenName);
                std::cout << "Token #" << info.id << " (" << info.name << "):\n" << token << "\n";
            } else if (*tokenList) {
                for (const auto& t : store.tokens()) {
                    std::cout << "#" << t.id << "  " << t.name << "\n";
                }
            } else if (*tokenRevoke) {
                return store.revokeToken(tokenId) ? 0 : 1;
            }
            return 0;
        }
    } catch (const ConfigError& e) {
        spdlog::critical("Konfigurationsfehler: {}", e.what());
        return 78;  // EX_CONFIG – systemd startet bei Konfigurationsfehlern nicht endlos neu
    } catch (const std::exception& e) {
        spdlog::critical("{}", e.what());
        return 1;
    }
    return 0;
}
