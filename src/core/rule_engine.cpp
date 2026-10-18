#include "core/rule_engine.hpp"

#include <spdlog/spdlog.h>

#include <format>
#include <random>
#include <utility>

namespace destillator {
namespace {

std::string newRuleId() {
    static std::mt19937_64 rng{std::random_device{}()};
    return std::format("r{:012x}", rng() & 0xFFFFFFFFFFFFULL);
}

std::string alarmKey(const Rule& rule) {
    return "rule:" + rule.id;
}

}  // namespace

std::string_view toString(RuleState s) {
    switch (s) {
        case RuleState::Disabled:
            return "disabled";
        case RuleState::Inactive:
            return "inactive";
        case RuleState::Pending:
            return "pending";
        case RuleState::Active:
            return "active";
        case RuleState::Fault:
            return "fault";
    }
    return "inactive";
}

RuleState RuleEngine::Entry::state() const {
    if (!rule.enabled) {
        return RuleState::Disabled;
    }
    if (fault) {
        return RuleState::Fault;
    }
    if (active) {
        return RuleState::Active;
    }
    return pendingSince ? RuleState::Pending : RuleState::Inactive;
}

RuleEngine::RuleEngine(Executor& executor, EventBus& bus, SensorService& sensors,
                       RelayService& relays, AlarmManager& alarms, RuleStore& store)
    : executor_(executor),
      bus_(bus),
      sensors_(sensors),
      relays_(relays),
      alarms_(alarms),
      store_(store),
      subscription_(bus.subscribe([this](const Event& e) {
          if (const auto* ch = std::get_if<ChannelEvent>(&e)) {
              onChannel(ch->state);
          } else if (const auto* r = std::get_if<RelayEvent>(&e)) {
              onRelay(r->state);
          }
      })) {
    for (const auto& relay : relays_.relays()) {
        relayModes_[relay.id] = relay.mode;
    }
    for (auto& rule : store_.loadRules()) {
        Entry entry;
        entry.rule = std::move(rule);
        entries_.emplace(entry.rule.id, std::move(entry));
    }
    spdlog::info("{} Regel(n) geladen", entries_.size());
}

RuleEngine::~RuleEngine() {
    bus_.unsubscribe(subscription_);
}

std::vector<RuleView> RuleEngine::rules() const {
    std::vector<RuleView> out;
    out.reserve(entries_.size());
    for (const auto& [id, e] : entries_) {
        out.push_back({e.rule, e.state()});
    }
    return out;
}

std::optional<RuleView> RuleEngine::rule(const std::string& id) const {
    const auto it = entries_.find(id);
    if (it == entries_.end()) {
        return std::nullopt;
    }
    return RuleView{it->second.rule, it->second.state()};
}

void RuleEngine::validate(const Rule& rule) const {
    if (sensors_.channel(rule.channelId) == nullptr) {
        throw RuleError(std::format("Unbekannter Kanal '{}'", rule.channelId));
    }
    for (const auto& a : rule.relayActions) {
        if (relays_.relay(a.relayId) == nullptr) {
            throw RuleError(std::format("Unbekanntes Relais '{}'", a.relayId));
        }
    }
}

RuleView RuleEngine::upsert(Rule rule) {
    validate(rule);
    if (rule.id.empty()) {
        rule.id = newRuleId();
    } else if (auto it = entries_.find(rule.id); it != entries_.end()) {
        // Alte Definition sauber beenden, damit keine Relais "hängen" bleiben.
        deactivate(it->second, "Regel geändert");
        entries_.erase(it);
    } else {
        throw RuleError(std::format("Unbekannte Regel '{}'", rule.id));
    }
    store_.saveRule(rule);
    auto& entry = entries_[rule.id];
    entry.rule = std::move(rule);
    spdlog::info("Regel '{}' gespeichert", entry.rule.name);
    if (const auto* ch = sensors_.channel(entry.rule.channelId)) {
        onChannel(*ch);  // sofort mit aktuellem Wert bewerten
    }
    publishState(entry);
    return {entry.rule, entry.state()};
}

bool RuleEngine::remove(const std::string& id) {
    const auto it = entries_.find(id);
    if (it == entries_.end()) {
        return false;
    }
    deactivate(it->second, "Regel gelöscht");
    store_.deleteRule(id);
    entries_.erase(it);
    bus_.publish(RuleStateEvent{id, "deleted"});
    return true;
}

void RuleEngine::onChannel(const ChannelState& state) {
    for (auto& [id, entry] : entries_) {
        if (entry.rule.channelId != state.channel.id || !entry.rule.enabled) {
            continue;
        }
        const auto before = entry.state();
        if (state.status == ChannelStatus::Fault) {
            if (!entry.fault) {
                entry.fault = true;
                entry.pendingSince.reset();
                // Sicherer Zustand für alle Relais dieser Regel (nur im Automatikmodus).
                for (const auto& a : entry.rule.relayActions) {
                    relays_.toSafeState(a.relayId);
                }
            }
        } else if (state.status == ChannelStatus::Ok && state.value) {
            if (entry.fault) {
                entry.fault = false;
                if (entry.active) {
                    applyRelayActions(entry, true);  // nach Störung wiederherstellen
                }
            }
            evaluate(entry, *state.value);
        }
        if (entry.state() != before) {
            publishState(entry);
        }
    }
}

void RuleEngine::onRelay(const RelayState& state) {
    // Nur beim Wechsel Hand → Automatik setzen aktive Regeln ihren Sollzustand erneut durch.
    // (Nicht bei jedem Schaltvorgang – widersprüchliche Regeln würden sich sonst gegenseitig
    // endlos umschalten.)
    const auto previous = std::exchange(relayModes_[state.id], state.mode);
    if (state.mode != RelayMode::Auto || previous != RelayMode::Manual) {
        return;
    }
    for (const auto& [id, entry] : entries_) {
        if (!entry.active || entry.fault || !entry.rule.enabled) {
            continue;
        }
        for (const auto& a : entry.rule.relayActions) {
            if (a.relayId == state.id && state.on != a.on) {
                relays_.set(a.relayId, a.on, SwitchSource::Rule);
            }
        }
    }
}

void RuleEngine::evaluate(Entry& entry, double value) {
    const auto& rule = entry.rule;
    if (entry.active) {
        if (rule.clearConditionMet(value)) {
            deactivate(entry, describe(rule, value));
        }
        return;
    }
    if (!rule.conditionMet(value)) {
        entry.pendingSince.reset();
        return;
    }
    const auto now = executor_.now();
    if (!entry.pendingSince) {
        entry.pendingSince = now;
    }
    const auto delay =
        std::chrono::duration_cast<Duration>(std::chrono::duration<double>(rule.delayS));
    if (now - *entry.pendingSince >= delay) {
        activate(entry, value);
    }
}

void RuleEngine::activate(Entry& entry, double value) {
    entry.active = true;
    entry.pendingSince.reset();
    const auto& rule = entry.rule;
    spdlog::info("Regel '{}' aktiv ({})", rule.name, describe(rule, value));
    applyRelayActions(entry, true);
    if (rule.notify) {
        alarms_.raise(alarmKey(rule), rule.name, describe(rule, value), rule.notify->severity,
                      true);
    }
}

void RuleEngine::deactivate(Entry& entry, const std::string& reason) {
    entry.pendingSince.reset();
    if (!entry.active) {
        return;
    }
    entry.active = false;
    const auto& rule = entry.rule;
    spdlog::info("Regel '{}' aufgehoben ({})", rule.name, reason);
    applyRelayActions(entry, false);
    if (rule.notify) {
        alarms_.clear(alarmKey(rule), std::format("{}: {}", rule.name, reason),
                      rule.notify->notifyOnClear);
    }
}

void RuleEngine::applyRelayActions(const Entry& entry, bool active) {
    for (const auto& a : entry.rule.relayActions) {
        if (active) {
            relays_.set(a.relayId, a.on, SwitchSource::Rule);
        } else if (a.revertOnClear) {
            relays_.set(a.relayId, !a.on, SwitchSource::Rule);
        }
    }
}

void RuleEngine::publishState(const Entry& entry) {
    bus_.publish(RuleStateEvent{entry.rule.id, std::string{toString(entry.state())}});
}

std::string RuleEngine::describe(const Rule& rule, double value) const {
    const auto* ch = sensors_.channel(rule.channelId);
    const std::string name = ch != nullptr ? ch->channel.name : rule.channelId;
    const std::string_view unit = ch != nullptr ? unitOf(ch->channel.quantity) : "";
    return std::format("{} {:.1f} {} (Schwelle {} {:.1f} {})", name, value, unit,
                       rule.comparison == Comparison::Above ? ">" : "<", rule.threshold, unit);
}

}  // namespace destillator
