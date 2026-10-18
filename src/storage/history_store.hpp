#pragma once

#include <SQLiteCpp/Database.h>

#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

#include "core/config.hpp"
#include "core/types.hpp"

namespace destillator::storage {

struct HistoryPoint {
    std::int64_t ts = 0;  ///< Unix-Zeit in ms (Beginn des Intervalls)
    double avg = 0;
    double min = 0;
    double max = 0;
};

/// Messwert-Historie: Rohdaten (abgetastet) plus Minutenaggregate.
///
/// ``record`` puffert nur im Speicher (schnell, vom Core-Thread aufgerufen);
/// ``flush`` schreibt gebündelt – das schont die SD-Karte. Thread-sicher.
class HistoryStore {
public:
    HistoryStore(const std::filesystem::path& path, StorageConfig config);
    ~HistoryStore();
    HistoryStore(const HistoryStore&) = delete;
    HistoryStore& operator=(const HistoryStore&) = delete;
    HistoryStore(HistoryStore&&) = delete;
    HistoryStore& operator=(HistoryStore&&) = delete;

    void record(const std::string& channel, SystemTime at, double value);
    void flush();
    /// Löscht Daten, die älter als die konfigurierte Aufbewahrungsdauer sind.
    void purge(SystemTime now);

    /// Zeitreihe mit höchstens ``maxPoints`` Punkten (Mittel/Min/Max je Intervall).
    [[nodiscard]] std::vector<HistoryPoint> query(const std::string& channel, SystemTime from,
                                                  SystemTime to, int maxPoints) const;

private:
    struct Raw {
        std::string channel;
        std::int64_t ts;
        double value;
    };
    struct Aggregate {
        double min;
        double max;
        double sum;
        std::int64_t count;
    };

    StorageConfig config_;
    std::mutex bufferMutex_;
    std::vector<Raw> raw_;
    std::map<std::pair<std::string, std::int64_t>, Aggregate> aggregates_;
    std::map<std::string, std::int64_t> lastRawTs_;

    mutable std::mutex dbMutex_;
    std::unique_ptr<SQLite::Database> db_;
};

}  // namespace destillator::storage
