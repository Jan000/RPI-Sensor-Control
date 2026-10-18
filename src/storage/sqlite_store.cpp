#include "storage/sqlite_store.hpp"

#include <SQLiteCpp/Statement.h>
#include <openssl/evp.h>
#include <openssl/rand.h>
#include <spdlog/spdlog.h>

#include <array>
#include <format>

#include "storage/database.hpp"

namespace destillator::storage {
namespace {

std::string_view kindName(LabelKind kind) {
    return kind == LabelKind::Channel ? "channel" : "relay";
}

std::int64_t nowMillis() {
    return toUnixMillis(std::chrono::system_clock::now());
}

void bindOptionalTime(SQLite::Statement& stmt, int index, const std::optional<SystemTime>& t) {
    if (t) {
        stmt.bind(index, toUnixMillis(*t));
    } else {
        stmt.bind(index);  // NULL
    }
}

std::optional<SystemTime> optionalTime(const SQLite::Column& c) {
    if (c.isNull()) {
        return std::nullopt;
    }
    return fromUnixMillis(c.getInt64());
}

}  // namespace

std::string sha256Hex(std::string_view data) {
    std::array<unsigned char, EVP_MAX_MD_SIZE> digest{};
    unsigned int length = 0;
    if (EVP_Digest(data.data(), data.size(), digest.data(), &length, EVP_sha256(), nullptr) != 1) {
        throw std::runtime_error("SHA-256 fehlgeschlagen");
    }
    std::string hex;
    hex.reserve(length * 2);
    for (unsigned int i = 0; i < length; ++i) {
        hex += std::format("{:02x}", digest.at(i));
    }
    return hex;
}

std::string randomToken() {
    static constexpr std::string_view kAlphabet =
        "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";
    std::array<unsigned char, 43> bytes{};
    if (RAND_bytes(bytes.data(), static_cast<int>(bytes.size())) != 1) {
        throw std::runtime_error("Zufallszahlengenerator nicht verfügbar");
    }
    std::string token;
    token.reserve(bytes.size());
    for (const auto b : bytes) {
        token += kAlphabet[b % kAlphabet.size()];  // 256 % 64 == 0 → gleichverteilt
    }
    return token;
}

SqliteStore::SqliteStore(const std::filesystem::path& path) : db_(openDatabase(path)) {
}

void SqliteStore::closeStaleAlarms() {
    const std::lock_guard lock{mutex_};
    SQLite::Statement stmt{*db_, "UPDATE alarms SET cleared_at = ? WHERE cleared_at IS NULL"};
    stmt.bind(1, nowMillis());
    if (const int n = stmt.exec(); n > 0) {
        spdlog::info("{} Alarm(e) aus vorherigem Lauf geschlossen", n);
    }
}

std::map<std::string, std::string> SqliteStore::labels(LabelKind kind) const {
    const std::lock_guard lock{mutex_};
    SQLite::Statement stmt{*db_, "SELECT id, name FROM labels WHERE kind = ?"};
    stmt.bind(1, std::string{kindName(kind)});
    std::map<std::string, std::string> out;
    while (stmt.executeStep()) {
        out.emplace(stmt.getColumn(0).getString(), stmt.getColumn(1).getString());
    }
    return out;
}

void SqliteStore::setLabel(LabelKind kind, const std::string& id, const std::string& name) {
    const std::lock_guard lock{mutex_};
    SQLite::Statement stmt{*db_,
                           "INSERT INTO labels (kind, id, name) VALUES (?, ?, ?) "
                           "ON CONFLICT (kind, id) DO UPDATE SET name = excluded.name"};
    stmt.bind(1, std::string{kindName(kind)});
    stmt.bind(2, id);
    stmt.bind(3, name);
    stmt.exec();
}

std::map<std::string, RelayMode> SqliteStore::relayModes() const {
    const std::lock_guard lock{mutex_};
    SQLite::Statement stmt{*db_, "SELECT id, mode FROM relay_modes"};
    std::map<std::string, RelayMode> out;
    while (stmt.executeStep()) {
        if (auto mode = relayModeFromString(stmt.getColumn(1).getString())) {
            out.emplace(stmt.getColumn(0).getString(), *mode);
        }
    }
    return out;
}

void SqliteStore::setRelayMode(const std::string& id, RelayMode mode) {
    const std::lock_guard lock{mutex_};
    SQLite::Statement stmt{*db_,
                           "INSERT INTO relay_modes (id, mode) VALUES (?, ?) "
                           "ON CONFLICT (id) DO UPDATE SET mode = excluded.mode"};
    stmt.bind(1, id);
    stmt.bind(2, std::string{toString(mode)});
    stmt.exec();
}

std::vector<Rule> SqliteStore::loadRules() const {
    const std::lock_guard lock{mutex_};
    SQLite::Statement stmt{*db_, "SELECT id, definition FROM rules ORDER BY id"};
    std::vector<Rule> out;
    while (stmt.executeStep()) {
        const auto id = stmt.getColumn(0).getString();
        try {
            auto rule = nlohmann::json::parse(stmt.getColumn(1).getString()).get<Rule>();
            rule.id = id;
            out.push_back(std::move(rule));
        } catch (const std::exception& e) {
            spdlog::error("Regel '{}' in der Datenbank ist ungültig und wird ignoriert: {}", id,
                          e.what());
        }
    }
    return out;
}

void SqliteStore::saveRule(const Rule& rule) {
    const std::lock_guard lock{mutex_};
    SQLite::Statement stmt{*db_,
                           "INSERT INTO rules (id, definition, updated_at) VALUES (?, ?, ?) "
                           "ON CONFLICT (id) DO UPDATE SET definition = excluded.definition, "
                           "updated_at = excluded.updated_at"};
    stmt.bind(1, rule.id);
    stmt.bind(2, nlohmann::json(rule).dump());
    stmt.bind(3, nowMillis());
    stmt.exec();
}

void SqliteStore::deleteRule(const std::string& id) {
    const std::lock_guard lock{mutex_};
    SQLite::Statement stmt{*db_, "DELETE FROM rules WHERE id = ?"};
    stmt.bind(1, id);
    stmt.exec();
}

std::int64_t SqliteStore::insertAlarm(const Alarm& alarm) {
    const std::lock_guard lock{mutex_};
    SQLite::Statement stmt{*db_,
                           "INSERT INTO alarms (key, message, severity, raised_at, cleared_at, "
                           "acked_at) VALUES (?, ?, ?, ?, ?, ?)"};
    stmt.bind(1, alarm.key);
    stmt.bind(2, alarm.message);
    stmt.bind(3, std::string{toString(alarm.severity)});
    stmt.bind(4, toUnixMillis(alarm.raisedAt));
    bindOptionalTime(stmt, 5, alarm.clearedAt);
    bindOptionalTime(stmt, 6, alarm.ackedAt);
    stmt.exec();
    return db_->getLastInsertRowid();
}

void SqliteStore::updateAlarm(const Alarm& alarm) {
    const std::lock_guard lock{mutex_};
    SQLite::Statement stmt{*db_, "UPDATE alarms SET cleared_at = ?, acked_at = ? WHERE id = ?"};
    bindOptionalTime(stmt, 1, alarm.clearedAt);
    bindOptionalTime(stmt, 2, alarm.ackedAt);
    stmt.bind(3, alarm.id);
    stmt.exec();
}

std::vector<Alarm> SqliteStore::recentAlarms(int limit) const {
    const std::lock_guard lock{mutex_};
    SQLite::Statement stmt{*db_,
                           "SELECT id, key, message, severity, raised_at, cleared_at, acked_at "
                           "FROM alarms ORDER BY raised_at DESC LIMIT ?"};
    stmt.bind(1, limit);
    std::vector<Alarm> out;
    while (stmt.executeStep()) {
        Alarm a;
        a.id = stmt.getColumn(0).getInt64();
        a.key = stmt.getColumn(1).getString();
        a.message = stmt.getColumn(2).getString();
        a.severity = severityFromString(stmt.getColumn(3).getString()).value_or(Severity::Warning);
        a.raisedAt = fromUnixMillis(stmt.getColumn(4).getInt64());
        a.clearedAt = optionalTime(stmt.getColumn(5));
        a.ackedAt = optionalTime(stmt.getColumn(6));
        out.push_back(std::move(a));
    }
    return out;
}

std::pair<TokenInfo, std::string> SqliteStore::createToken(const std::string& name) {
    auto token = randomToken();
    const std::lock_guard lock{mutex_};
    SQLite::Statement stmt{*db_, "INSERT INTO tokens (name, hash, created_at) VALUES (?, ?, ?)"};
    const auto created = std::chrono::system_clock::now();
    stmt.bind(1, name);
    stmt.bind(2, sha256Hex(token));
    stmt.bind(3, toUnixMillis(created));
    stmt.exec();
    TokenInfo info{.id = db_->getLastInsertRowid(),
                   .name = name,
                   .createdAt = created,
                   .lastUsedAt = std::nullopt};
    return {info, std::move(token)};
}

std::optional<std::int64_t> SqliteStore::verifyToken(const std::string& token) {
    if (token.empty()) {
        return std::nullopt;
    }
    const auto hash = sha256Hex(token);
    const std::lock_guard lock{mutex_};
    SQLite::Statement stmt{*db_, "SELECT id FROM tokens WHERE hash = ?"};
    stmt.bind(1, hash);
    if (!stmt.executeStep()) {
        return std::nullopt;
    }
    const auto id = stmt.getColumn(0).getInt64();
    SQLite::Statement touch{*db_, "UPDATE tokens SET last_used_at = ? WHERE id = ?"};
    touch.bind(1, nowMillis());
    touch.bind(2, id);
    touch.exec();
    return id;
}

std::vector<TokenInfo> SqliteStore::tokens() const {
    const std::lock_guard lock{mutex_};
    SQLite::Statement stmt{*db_,
                           "SELECT id, name, created_at, last_used_at FROM tokens ORDER BY id"};
    std::vector<TokenInfo> out;
    while (stmt.executeStep()) {
        out.push_back({.id = stmt.getColumn(0).getInt64(),
                       .name = stmt.getColumn(1).getString(),
                       .createdAt = fromUnixMillis(stmt.getColumn(2).getInt64()),
                       .lastUsedAt = optionalTime(stmt.getColumn(3))});
    }
    return out;
}

bool SqliteStore::revokeToken(std::int64_t id) {
    const std::lock_guard lock{mutex_};
    SQLite::Statement stmt{*db_, "DELETE FROM tokens WHERE id = ?"};
    stmt.bind(1, id);
    return stmt.exec() > 0;
}

}  // namespace destillator::storage
