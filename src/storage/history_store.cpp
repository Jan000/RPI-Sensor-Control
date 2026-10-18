#include "storage/history_store.hpp"

#include <SQLiteCpp/Statement.h>
#include <SQLiteCpp/Transaction.h>
#include <spdlog/spdlog.h>

#include <algorithm>
#include <cmath>

#include "storage/database.hpp"

namespace destillator::storage {
namespace {

constexpr std::int64_t kMinuteMs = 60'000;
constexpr std::int64_t kDayMs = 86'400'000;

}  // namespace

HistoryStore::HistoryStore(const std::filesystem::path& path, StorageConfig config)
    : config_(std::move(config)), db_(openDatabase(path)) {
}

HistoryStore::~HistoryStore() {
    try {
        flush();
    } catch (const std::exception& e) {
        spdlog::error("Historie konnte beim Beenden nicht gespeichert werden: {}", e.what());
    }
}

void HistoryStore::record(const std::string& channel, SystemTime at, double value) {
    const auto ts = toUnixMillis(at);
    const std::lock_guard lock{bufferMutex_};
    const auto rawIntervalMs = static_cast<std::int64_t>(config_.rawIntervalS * 1000);
    auto& last = lastRawTs_[channel];
    if (ts - last >= rawIntervalMs) {
        raw_.push_back({channel, ts, value});
        last = ts;
    }
    const auto minute = ts / kMinuteMs;
    auto [it, inserted] = aggregates_.try_emplace({channel, minute}, Aggregate{value, value, 0, 0});
    auto& agg = it->second;
    agg.min = std::min(agg.min, value);
    agg.max = std::max(agg.max, value);
    agg.sum += value;
    ++agg.count;
}

void HistoryStore::flush() {
    std::vector<Raw> raw;
    std::map<std::pair<std::string, std::int64_t>, Aggregate> aggregates;
    {
        const std::lock_guard lock{bufferMutex_};
        raw.swap(raw_);
        aggregates.swap(aggregates_);
    }
    if (raw.empty() && aggregates.empty()) {
        return;
    }
    const std::lock_guard lock{dbMutex_};
    SQLite::Transaction tx{*db_};
    SQLite::Statement insertRaw{*db_, "INSERT INTO readings (channel, ts, value) VALUES (?, ?, ?)"};
    for (const auto& r : raw) {
        insertRaw.bind(1, r.channel);
        insertRaw.bind(2, r.ts);
        insertRaw.bind(3, r.value);
        insertRaw.exec();
        insertRaw.reset();
    }
    // Teilaggregate derselben Minute (über mehrere Flushes) zusammenführen.
    SQLite::Statement upsert{
        *db_,
        "INSERT INTO readings_1m (channel, minute, min, max, sum, count) "
        "VALUES (?, ?, ?, ?, ?, ?) ON CONFLICT (channel, minute) DO UPDATE SET "
        "min = MIN(min, excluded.min), max = MAX(max, excluded.max), "
        "sum = sum + excluded.sum, count = count + excluded.count"};
    for (const auto& [key, a] : aggregates) {
        upsert.bind(1, key.first);
        upsert.bind(2, key.second);
        upsert.bind(3, a.min);
        upsert.bind(4, a.max);
        upsert.bind(5, a.sum);
        upsert.bind(6, a.count);
        upsert.exec();
        upsert.reset();
    }
    tx.commit();
}

void HistoryStore::purge(SystemTime now) {
    const auto nowMs = toUnixMillis(now);
    const std::lock_guard lock{dbMutex_};
    SQLite::Statement raw{*db_, "DELETE FROM readings WHERE ts < ?"};
    raw.bind(1, nowMs - config_.rawRetentionDays * kDayMs);
    const int rawDeleted = raw.exec();
    SQLite::Statement agg{*db_, "DELETE FROM readings_1m WHERE minute < ?"};
    agg.bind(1, (nowMs - config_.aggregateRetentionDays * kDayMs) / kMinuteMs);
    const int aggDeleted = agg.exec();
    if (rawDeleted + aggDeleted > 0) {
        spdlog::info("Historie bereinigt: {} Rohwerte, {} Minutenwerte gelöscht", rawDeleted,
                     aggDeleted);
    }
}

std::vector<HistoryPoint> HistoryStore::query(const std::string& channel, SystemTime from,
                                              SystemTime to, int maxPoints) const {
    const auto fromMs = toUnixMillis(from);
    const auto toMs = toUnixMillis(to);
    if (toMs <= fromMs || maxPoints <= 0) {
        return {};
    }
    const auto nowMs = toUnixMillis(std::chrono::system_clock::now());
    // Für kurze, aktuelle Zeiträume Rohdaten, sonst Minutenaggregate.
    const bool useRaw =
        fromMs >= nowMs - config_.rawRetentionDays * kDayMs && toMs - fromMs <= 6 * 3'600'000;
    const auto minBucket = useRaw ? std::int64_t{1000} : kMinuteMs;
    auto bucket = std::max(minBucket, (toMs - fromMs + maxPoints - 1) / maxPoints);
    if (!useRaw) {
        bucket = (bucket + kMinuteMs - 1) / kMinuteMs * kMinuteMs;  // ganze Minuten
    }

    const std::lock_guard lock{dbMutex_};
    std::vector<HistoryPoint> out;
    if (useRaw) {
        SQLite::Statement stmt{*db_,
                               "SELECT (ts / ?1) * ?1, AVG(value), MIN(value), MAX(value) "
                               "FROM readings WHERE channel = ?2 AND ts >= ?3 AND ts < ?4 "
                               "GROUP BY ts / ?1 ORDER BY 1"};
        stmt.bind(1, bucket);
        stmt.bind(2, channel);
        stmt.bind(3, fromMs);
        stmt.bind(4, toMs);
        while (stmt.executeStep()) {
            out.push_back({stmt.getColumn(0).getInt64(), stmt.getColumn(1).getDouble(),
                           stmt.getColumn(2).getDouble(), stmt.getColumn(3).getDouble()});
        }
    } else {
        const auto bucketMinutes = bucket / kMinuteMs;
        SQLite::Statement stmt{*db_,
                               "SELECT (minute / ?1) * ?1, SUM(sum) / SUM(count), MIN(min), "
                               "MAX(max) FROM readings_1m WHERE channel = ?2 AND minute >= ?3 "
                               "AND minute < ?4 GROUP BY minute / ?1 ORDER BY 1"};
        stmt.bind(1, bucketMinutes);
        stmt.bind(2, channel);
        stmt.bind(3, fromMs / kMinuteMs);
        stmt.bind(4, (toMs + kMinuteMs - 1) / kMinuteMs);
        while (stmt.executeStep()) {
            out.push_back({stmt.getColumn(0).getInt64() * kMinuteMs, stmt.getColumn(1).getDouble(),
                           stmt.getColumn(2).getDouble(), stmt.getColumn(3).getDouble()});
        }
    }
    return out;
}

}  // namespace destillator::storage
