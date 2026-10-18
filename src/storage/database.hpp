#pragma once

#include <SQLiteCpp/Database.h>

#include <filesystem>
#include <memory>

namespace destillator::storage {

/// Öffnet die SQLite-Datenbank (WAL-Modus) und spielt Schema-Migrationen ein.
/// Jede Komponente bekommt ihre eigene Verbindung – SQLite-Verbindungen sind nicht
/// für gleichzeitige Nutzung aus mehreren Threads gedacht.
std::unique_ptr<SQLite::Database> openDatabase(const std::filesystem::path& path);

/// Aktuelle Schema-Version (PRAGMA user_version).
int schemaVersion(SQLite::Database& db);

}  // namespace destillator::storage
