#pragma once

#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "core/events.hpp"
#include "core/ports.hpp"
#include "core/types.hpp"
#include "hal/interfaces.hpp"

namespace destillator {

/// Verwaltet alle Relais. Läuft auf dem Core-Executor.
///
/// Modus *Automatik*: Regeln und Regelkreise dürfen schalten.
/// Modus *Hand*: nur der Nutzer schaltet; ein manueller Schaltbefehl wechselt
/// automatisch in den Handmodus. Safety-Abschaltungen wirken nur im Automatikmodus.
class RelayService {
public:
    struct RelayInfo {
        std::string id;
        std::string name;
        bool safeState = false;
        std::unique_ptr<hal::BinaryOutput> output;
    };

    enum class Result { Ok, UnknownRelay, Ignored, HardwareError };

    RelayService(EventBus& bus, SettingsStore& settings, std::vector<RelayInfo> relays);
    ~RelayService();
    RelayService(const RelayService&) = delete;
    RelayService& operator=(const RelayService&) = delete;
    RelayService(RelayService&&) = delete;
    RelayService& operator=(RelayService&&) = delete;

    [[nodiscard]] std::vector<RelayState> relays() const;
    [[nodiscard]] const RelayState* relay(const std::string& id) const;

    Result set(const std::string& id, bool on, SwitchSource source);
    Result setMode(const std::string& id, RelayMode mode);
    bool rename(const std::string& id, const std::string& name);
    /// Relais im Automatikmodus in den sicheren Zustand schalten.
    Result toSafeState(const std::string& id);
    /// Alle Relais (unabhängig vom Modus) in den sicheren Zustand – beim Herunterfahren.
    void allToSafeState();

private:
    struct Entry {
        RelayState state;
        bool safeState;
        std::unique_ptr<hal::BinaryOutput> output;
    };

    Result apply(Entry& entry, bool on, SwitchSource source, bool forcePublish);

    EventBus& bus_;
    SettingsStore& settings_;
    std::map<std::string, Entry> relays_;
    std::vector<std::string> order_;
};

}  // namespace destillator
