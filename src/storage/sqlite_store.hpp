#pragma once

#include <SQLiteCpp/Database.h>

#include <filesystem>
#include <memory>
#include <mutex>
#include <optional>

#include "core/ports.hpp"

namespace destillator::storage {

struct TokenInfo {
    std::int64_t id = 0;
    std::string name;
    SystemTime createdAt;
    std::optional<SystemTime> lastUsedAt;
};

/// Zugangs-Tokens für API/App. Gespeichert wird nur der SHA-256-Hash.
class TokenStore : public Interface {
public:
    /// Erzeugt ein neues Token und liefert es im Klartext (nur dieses eine Mal sichtbar).
    virtual std::pair<TokenInfo, std::string> createToken(const std::string& name) = 0;
    /// Prüft ein Token; liefert dessen ID oder nichts.
    virtual std::optional<std::int64_t> verifyToken(const std::string& token) = 0;
    [[nodiscard]] virtual std::vector<TokenInfo> tokens() const = 0;
    virtual bool revokeToken(std::int64_t id) = 0;
};

/// SQLite-Implementierung aller Persistenz-Ports (außer Messwert-Historie).
/// Thread-sicher: wird vom Core-Thread und von HTTP-Threads (Tokens) genutzt.
class SqliteStore final : public SettingsStore,
                          public RuleStore,
                          public AlarmLog,
                          public TokenStore {
public:
    explicit SqliteStore(const std::filesystem::path& path);

    /// Beim Start: Alarme, die beim letzten Lauf aktiv waren, als aufgehoben markieren.
    void closeStaleAlarms();

    // SettingsStore
    [[nodiscard]] std::map<std::string, std::string> labels(LabelKind kind) const override;
    void setLabel(LabelKind kind, const std::string& id, const std::string& name) override;
    [[nodiscard]] std::map<std::string, RelayMode> relayModes() const override;
    void setRelayMode(const std::string& id, RelayMode mode) override;

    // RuleStore
    [[nodiscard]] std::vector<Rule> loadRules() const override;
    void saveRule(const Rule& rule) override;
    void deleteRule(const std::string& id) override;

    // AlarmLog
    std::int64_t insertAlarm(const Alarm& alarm) override;
    void updateAlarm(const Alarm& alarm) override;
    [[nodiscard]] std::vector<Alarm> recentAlarms(int limit) const override;

    // TokenStore
    std::pair<TokenInfo, std::string> createToken(const std::string& name) override;
    std::optional<std::int64_t> verifyToken(const std::string& token) override;
    [[nodiscard]] std::vector<TokenInfo> tokens() const override;
    bool revokeToken(std::int64_t id) override;

private:
    mutable std::mutex mutex_;
    std::unique_ptr<SQLite::Database> db_;
};

/// SHA-256 als Hex-String.
std::string sha256Hex(std::string_view data);
/// Kryptographisch zufälliges Token (URL-sicher, 43 Zeichen).
std::string randomToken();

}  // namespace destillator::storage
