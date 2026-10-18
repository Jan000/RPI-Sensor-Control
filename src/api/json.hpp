#pragma once

#include <nlohmann/json.hpp>

#include "core/events.hpp"
#include "core/rule_engine.hpp"
#include "core/types.hpp"
#include "storage/history_store.hpp"
#include "storage/sqlite_store.hpp"

/// JSON-Darstellung der API (Vertrag für Web-UI und Android-App, siehe docs/api.md).
namespace destillator::api {

nlohmann::json toJson(const ChannelState& s);
nlohmann::json toJson(const RelayState& s);
nlohmann::json toJson(const Alarm& a);
nlohmann::json toJson(const RuleView& r);
nlohmann::json toJson(const storage::HistoryPoint& p);
nlohmann::json toJson(const storage::TokenInfo& t);
/// Ereignis für den WebSocket-Stream: {"type": "...", "data": {...}}
nlohmann::json toJson(const Event& e);

}  // namespace destillator::api
