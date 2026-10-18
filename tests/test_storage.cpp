#include <gtest/gtest.h>

#include <filesystem>

#include "notify/ntfy_notifier.hpp"
#include "storage/history_store.hpp"
#include "storage/sqlite_store.hpp"

using namespace destillator;
using namespace destillator::storage;
using namespace std::chrono_literals;

namespace {

class TempDb : public ::testing::Test {
protected:
    TempDb()
        : path_(std::filesystem::temp_directory_path() /
                ("destillator-test-" +
                 std::string{::testing::UnitTest::GetInstance()->current_test_info()->name()} +
                 ".db")) {
        cleanup();
    }
    ~TempDb() override { cleanup(); }
    TempDb(const TempDb&) = delete;
    TempDb& operator=(const TempDb&) = delete;
    TempDb(TempDb&&) = delete;
    TempDb& operator=(TempDb&&) = delete;

    [[nodiscard]] const std::filesystem::path& path() const { return path_; }

private:
    void cleanup() const {
        for (const auto* suffix : {"", "-wal", "-shm"}) {
            std::filesystem::remove(path_.string() + suffix);
        }
    }
    std::filesystem::path path_;
};

using SqliteStoreTest = TempDb;
using HistoryStoreTest = TempDb;

TEST_F(SqliteStoreTest, PersistsSettingsAndRules) {
    {
        SqliteStore store{path()};
        store.setLabel(LabelKind::Channel, "a.temperature", "Kessel");
        store.setRelayMode("relay_1", RelayMode::Manual);
        Rule r;
        r.id = "r1";
        r.name = "Test";
        r.channelId = "a.temperature";
        r.notify = NotifyAction{};
        store.saveRule(r);
    }
    SqliteStore store{path()};
    EXPECT_EQ(store.labels(LabelKind::Channel).at("a.temperature"), "Kessel");
    EXPECT_TRUE(store.labels(LabelKind::Relay).empty());
    EXPECT_EQ(store.relayModes().at("relay_1"), RelayMode::Manual);
    ASSERT_EQ(store.loadRules().size(), 1U);
    store.deleteRule("r1");
    EXPECT_TRUE(store.loadRules().empty());
}

TEST_F(SqliteStoreTest, TokensAreHashedAndVerifiable) {
    SqliteStore store{path()};
    const auto [info, token] = store.createToken("Handy");
    EXPECT_EQ(token.size(), 43U);
    EXPECT_EQ(store.verifyToken(token), info.id);
    EXPECT_FALSE(store.verifyToken(token + "x"));
    EXPECT_FALSE(store.verifyToken(""));
    EXPECT_TRUE(store.revokeToken(info.id));
    EXPECT_FALSE(store.verifyToken(token));
}

TEST_F(SqliteStoreTest, AlarmsRoundTripAndStaleAreClosed) {
    SqliteStore store{path()};
    Alarm a;
    a.key = "rule:r1";
    a.message = "zu heiß";
    a.raisedAt = std::chrono::system_clock::now();
    a.id = store.insertAlarm(a);
    store.closeStaleAlarms();
    const auto alarms = store.recentAlarms(10);
    ASSERT_EQ(alarms.size(), 1U);
    EXPECT_EQ(alarms[0].message, "zu heiß");
    EXPECT_TRUE(alarms[0].clearedAt.has_value());
}

TEST_F(HistoryStoreTest, AggregatesAndQueriesRawData) {
    StorageConfig cfg;
    cfg.rawIntervalS = 0;
    HistoryStore history{path(), cfg};
    // Intervalle sind an der Epoche ausgerichtet → Start auf volle Minute legen.
    const auto start =
        std::chrono::floor<std::chrono::minutes>(std::chrono::system_clock::now() - 10min);
    for (int i = 0; i < 120; ++i) {
        history.record("a.temperature", start + std::chrono::seconds{i}, 20.0 + i % 10);
    }
    history.flush();
    const auto points = history.query("a.temperature", start, start + 2min, 2);
    ASSERT_EQ(points.size(), 2U);
    EXPECT_DOUBLE_EQ(points[0].min, 20.0);
    EXPECT_DOUBLE_EQ(points[0].max, 29.0);
    EXPECT_NEAR(points[0].avg, 24.5, 1e-9);
}

TEST_F(HistoryStoreTest, UsesMinuteAggregatesForLongRanges) {
    StorageConfig cfg;
    HistoryStore history{path(), cfg};
    const auto start = std::chrono::system_clock::now() - 48h;
    for (int i = 0; i < 60; ++i) {
        history.record("a.temperature", start + std::chrono::minutes{i}, 50.0);
    }
    history.flush();
    history.flush();  // zweiter Flush ohne Daten ist harmlos
    const auto points = history.query("a.temperature", start, start + 24h, 500);
    ASSERT_FALSE(points.empty());
    EXPECT_DOUBLE_EQ(points[0].avg, 50.0);
}

TEST(NtfyNotifier, BuildsJsonPayload) {
    notify::NtfyNotifier n{NtfyConfig{
        .enabled = true, .server = "http://127.0.0.1:9", .topic = "destillator-test", .token = ""}};
    const auto json = nlohmann::json::parse(
        n.payload({.title = "Titel", .message = "Nachricht", .severity = Severity::Critical}));
    EXPECT_EQ(json.at("topic"), "destillator-test");
    EXPECT_EQ(json.at("priority"), 5);
}

}  // namespace
