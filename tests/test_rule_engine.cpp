#include <gtest/gtest.h>

#include "core/rule_engine.hpp"
#include "fakes.hpp"
#include "hal/mock.hpp"

using namespace destillator;
using namespace destillator::testing;
using namespace std::chrono_literals;

namespace {

constexpr auto kChannel = "pt100_1.temperature";

class RuleEngineTest : public ::testing::Test {
protected:
    RuleEngineTest() {
        std::vector<RelayService::RelayInfo> relayInfos;
        auto out = std::make_unique<hal::MockOutput>(false);
        output = out.get();
        relayInfos.push_back(
            {.id = "relay_1", .name = "Kühlung", .safeState = false, .output = std::move(out)});
        sensors = std::make_unique<SensorService>(
            bus, settings,
            std::vector<SensorService::SensorInfo>{{.id = "pt100_1",
                                                    .name = "Kolonne",
                                                    .quantities = {Quantity::Temperature},
                                                    .faultAfter = 1}});
        relays = std::make_unique<RelayService>(bus, settings, std::move(relayInfos));
        alarms = std::make_unique<AlarmManager>(executor, bus, alarmLog, notifier, 300s);
        engine = std::make_unique<RuleEngine>(executor, bus, *sensors, *relays, *alarms, store);
    }

    void feed(double value) {
        sensors->onReading("pt100_1", {{Quantity::Temperature, value}},
                           std::chrono::system_clock::now(), executor.now());
    }

    static Rule coolingRule() {
        Rule r;
        r.name = "Kühlung bei Überhitzung";
        r.channelId = kChannel;
        r.comparison = Comparison::Above;
        r.threshold = 78.0;
        r.hysteresis = 1.0;
        r.relayActions.push_back({.relayId = "relay_1", .on = true, .revertOnClear = true});
        r.notify = NotifyAction{.severity = Severity::Warning, .notifyOnClear = true};
        return r;
    }

    ManualExecutor executor;
    EventBus bus;
    FakeSettings settings;
    FakeRuleStore store;
    FakeAlarmLog alarmLog;
    FakeNotifier notifier;
    hal::MockOutput* output = nullptr;
    std::unique_ptr<SensorService> sensors;
    std::unique_ptr<RelayService> relays;
    std::unique_ptr<AlarmManager> alarms;
    std::unique_ptr<RuleEngine> engine;
};

TEST_F(RuleEngineTest, ActivatesAboveThresholdAndClearsWithHysteresis) {
    const auto id = engine->upsert(coolingRule()).rule.id;
    feed(77.0);
    EXPECT_FALSE(output->isOn());
    feed(78.5);
    EXPECT_TRUE(output->isOn());
    EXPECT_EQ(engine->rule(id)->state, RuleState::Active);
    ASSERT_EQ(notifier.sent.size(), 1U);

    feed(77.5);  // unter Schwelle, aber innerhalb der Hysterese
    EXPECT_TRUE(output->isOn());
    feed(76.9);
    EXPECT_FALSE(output->isOn());
    EXPECT_EQ(engine->rule(id)->state, RuleState::Inactive);
    EXPECT_EQ(notifier.sent.size(), 2U);  // Entwarnung
    EXPECT_TRUE(alarms->active().empty());
}

TEST_F(RuleEngineTest, RespectsDelay) {
    auto rule = coolingRule();
    rule.delayS = 10;
    const auto id = engine->upsert(rule).rule.id;
    feed(80.0);
    EXPECT_EQ(engine->rule(id)->state, RuleState::Pending);
    executor.advance(5s);
    feed(80.0);
    EXPECT_FALSE(output->isOn());
    executor.advance(5s);
    feed(80.0);
    EXPECT_TRUE(output->isOn());
}

TEST_F(RuleEngineTest, PendingResetsWhenConditionDrops) {
    auto rule = coolingRule();
    rule.delayS = 10;
    engine->upsert(rule);
    feed(80.0);
    executor.advance(8s);
    feed(70.0);
    executor.advance(8s);
    feed(80.0);
    EXPECT_FALSE(output->isOn());
}

TEST_F(RuleEngineTest, SensorFaultForcesSafeStateAndRaisesAlarm) {
    const auto id = engine->upsert(coolingRule()).rule.id;
    feed(80.0);
    ASSERT_TRUE(output->isOn());
    sensors->onError("pt100_1", "Fühler offen", std::chrono::system_clock::now());
    EXPECT_FALSE(output->isOn());
    EXPECT_EQ(engine->rule(id)->state, RuleState::Fault);
    EXPECT_TRUE(alarms->isActive("fault:pt100_1.temperature"));

    feed(80.0);  // Sensor wieder da, Bedingung weiterhin erfüllt
    EXPECT_TRUE(output->isOn());
    EXPECT_FALSE(alarms->isActive("fault:pt100_1.temperature"));
}

TEST_F(RuleEngineTest, ManualModeBlocksRulesUntilAutoRestored) {
    engine->upsert(coolingRule());
    relays->set("relay_1", false, SwitchSource::User);
    EXPECT_EQ(relays->relay("relay_1")->mode, RelayMode::Manual);
    feed(80.0);
    EXPECT_FALSE(output->isOn());
    relays->setMode("relay_1", RelayMode::Auto);
    EXPECT_TRUE(output->isOn());
}

TEST_F(RuleEngineTest, DeletingActiveRuleRevertsRelay) {
    const auto id = engine->upsert(coolingRule()).rule.id;
    feed(80.0);
    ASSERT_TRUE(output->isOn());
    EXPECT_TRUE(engine->remove(id));
    EXPECT_FALSE(output->isOn());
    EXPECT_TRUE(store.rules.empty());
}

TEST_F(RuleEngineTest, RejectsUnknownChannel) {
    auto rule = coolingRule();
    rule.channelId = "nope.temperature";
    EXPECT_THROW(engine->upsert(rule), RuleError);
}

TEST_F(RuleEngineTest, ImplausibleValueCountsAsError) {
    feed(2000.0);
    EXPECT_EQ(sensors->channel(kChannel)->status, ChannelStatus::Fault);
}

TEST_F(RuleEngineTest, RenotifyCooldownSuppressesFlapping) {
    auto rule = coolingRule();
    rule.hysteresis = 0.0;
    rule.notify->notifyOnClear = false;
    engine->upsert(rule);
    feed(80.0);
    feed(70.0);
    feed(80.0);
    EXPECT_EQ(notifier.sent.size(), 1U);
    executor.advance(301s);
    feed(70.0);
    feed(80.0);
    EXPECT_EQ(notifier.sent.size(), 2U);
}

TEST(RuleJson, RoundTrip) {
    Rule r;
    r.id = "r1";
    r.name = "Test";
    r.channelId = kChannel;
    r.comparison = Comparison::Below;
    r.threshold = 5.0;
    r.notify = NotifyAction{.severity = Severity::Critical, .notifyOnClear = false};
    const nlohmann::json j = r;
    const auto back = j.get<Rule>();
    EXPECT_EQ(back.comparison, Comparison::Below);
    EXPECT_EQ(back.notify->severity, Severity::Critical);
    EXPECT_FALSE(back.notify->notifyOnClear);
}

TEST(RuleJson, RequiresAnAction) {
    const auto j = nlohmann::json::parse(
        R"({"name":"x","channel_id":"a.temperature","comparison":"above","threshold":1})");
    EXPECT_THROW(j.get<Rule>(), RuleError);
}

}  // namespace
