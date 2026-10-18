#include "storage/database.hpp"

#include <SQLiteCpp/Transaction.h>
#include <spdlog/spdlog.h>

#include <array>
#include <format>
#include <mutex>
#include <string_view>

namespace destillator::storage {
namespace {

// Migrationen nur anhängen, nie nachträglich ändern.
constexpr std::array<std::string_view, 1> kMigrations{
    R"sql(
CREATE TABLE labels (
  kind TEXT NOT NULL,
  id   TEXT NOT NULL,
  name TEXT NOT NULL,
  PRIMARY KEY (kind, id)
) WITHOUT ROWID;

CREATE TABLE relay_modes (
  id   TEXT PRIMARY KEY,
  mode TEXT NOT NULL
) WITHOUT ROWID;

CREATE TABLE rules (
  id         TEXT PRIMARY KEY,
  definition TEXT NOT NULL,
  updated_at INTEGER NOT NULL
) WITHOUT ROWID;

CREATE TABLE alarms (
  id         INTEGER PRIMARY KEY AUTOINCREMENT,
  key        TEXT NOT NULL,
  message    TEXT NOT NULL,
  severity   TEXT NOT NULL,
  raised_at  INTEGER NOT NULL,
  cleared_at INTEGER,
  acked_at   INTEGER
);
CREATE INDEX alarms_raised ON alarms (raised_at);

CREATE TABLE tokens (
  id           INTEGER PRIMARY KEY AUTOINCREMENT,
  name         TEXT NOT NULL,
  hash         TEXT NOT NULL UNIQUE,
  created_at   INTEGER NOT NULL,
  last_used_at INTEGER
);

-- Rohdaten (ms-Zeitstempel), abgetastet im Abstand storage.raw_interval_s
CREATE TABLE readings (
  channel TEXT    NOT NULL,
  ts      INTEGER NOT NULL,
  value   REAL    NOT NULL
);
CREATE INDEX readings_channel_ts ON readings (channel, ts);

-- Minutenaggregate für lange Zeiträume
CREATE TABLE readings_1m (
  channel TEXT    NOT NULL,
  minute  INTEGER NOT NULL,
  min     REAL    NOT NULL,
  max     REAL    NOT NULL,
  sum     REAL    NOT NULL,
  count   INTEGER NOT NULL,
  PRIMARY KEY (channel, minute)
) WITHOUT ROWID;
)sql",
};

void migrate(SQLite::Database& db) {
    const int current = schemaVersion(db);
    const int target = static_cast<int>(kMigrations.size());
    for (int v = current; v < target; ++v) {
        SQLite::Transaction tx{db};
        db.exec(std::string{kMigrations.at(static_cast<std::size_t>(v))});
        db.exec(std::format("PRAGMA user_version = {}", v + 1));
        tx.commit();
        spdlog::info("Datenbank-Schema auf Version {} migriert", v + 1);
    }
}

}  // namespace

int schemaVersion(SQLite::Database& db) {
    return db.execAndGet("PRAGMA user_version").getInt();
}

std::unique_ptr<SQLite::Database> openDatabase(const std::filesystem::path& path) {
    if (path.has_parent_path()) {
        std::filesystem::create_directories(path.parent_path());
    }
    auto db = std::make_unique<SQLite::Database>(path.string(),
                                                 SQLite::OPEN_READWRITE | SQLite::OPEN_CREATE);
    db->setBusyTimeout(5000);
    db->exec("PRAGMA journal_mode = WAL");
    db->exec("PRAGMA synchronous = NORMAL");  // mit WAL: sicher bei Absturz, schont die SD-Karte
    db->exec("PRAGMA foreign_keys = ON");
    // Migration nur einmal pro Prozess und Datei gleichzeitig.
    static std::mutex migrationMutex;
    const std::lock_guard lock{migrationMutex};
    migrate(*db);
    return db;
}

}  // namespace destillator::storage
