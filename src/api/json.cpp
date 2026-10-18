#include "api/json.hpp"

namespace destillator::api {
namespace {

nlohmann::json time(const std::optional<SystemTime>& t) {
    return t ? nlohmann::json(toUnixMillis(*t)) : nlohmann::json(nullptr);
}

template <class... Ts>
struct Overloaded : Ts... {
    using Ts::operator()...;
};

}  // namespace

nlohmann::json toJson(const ChannelState& s) {
    return {
        {"id", s.channel.id},
        {"sensor_id", s.channel.sensorId},
        {"name", s.channel.name},
        {"quantity", toString(s.channel.quantity)},
        {"unit", unitOf(s.channel.quantity)},
        {"status", toString(s.status)},
        {"value", s.value ? nlohmann::json(*s.value) : nlohmann::json(nullptr)},
        {"updated_at", time(s.updatedAt)},
        {"error", s.error.empty() ? nlohmann::json(nullptr) : nlohmann::json(s.error)},
    };
}

nlohmann::json toJson(const RelayState& s) {
    return {
        {"id", s.id},
        {"name", s.name},
        {"on", s.on},
        {"mode", toString(s.mode)},
        {"last_source", toString(s.lastSource)},
        {"changed_at", time(s.changedAt)},
    };
}

nlohmann::json toJson(const Alarm& a) {
    return {
        {"id", a.id},
        {"key", a.key},
        {"message", a.message},
        {"severity", toString(a.severity)},
        {"active", a.active()},
        {"raised_at", toUnixMillis(a.raisedAt)},
        {"cleared_at", time(a.clearedAt)},
        {"acked_at", time(a.ackedAt)},
    };
}

nlohmann::json toJson(const RuleView& r) {
    nlohmann::json j = r.rule;
    j["state"] = toString(r.state);
    return j;
}

nlohmann::json toJson(const storage::HistoryPoint& p) {
    return nlohmann::json::array({p.ts, p.avg, p.min, p.max});
}

nlohmann::json toJson(const storage::TokenInfo& t) {
    return {
        {"id", t.id},
        {"name", t.name},
        {"created_at", toUnixMillis(t.createdAt)},
        {"last_used_at", time(t.lastUsedAt)},
    };
}

nlohmann::json toJson(const sys::NetworkStatus& s) {
    const auto text = [](const std::string& v) {
        return v.empty() ? nlohmann::json(nullptr) : nlohmann::json(v);
    };
    return {
        {"wifi",
         {{"available", s.wifiAvailable},
          {"connected", s.wifiConnected},
          {"ssid", text(s.wifiSsid)},
          {"signal", s.wifiConnected ? nlohmann::json(s.wifiSignal) : nlohmann::json(nullptr)},
          {"ip", text(s.wifiIp)}}},
        {"ethernet", {{"connected", s.ethernetConnected}, {"ip", text(s.ethernetIp)}}},
        {"ap_active", s.apActive},
    };
}

nlohmann::json toJson(const sys::WifiNetwork& n) {
    return {
        {"ssid", n.ssid},           {"signal", n.signal}, {"secured", n.secured},
        {"supported", n.supported}, {"active", n.active}, {"known", n.known},
    };
}

nlohmann::json toJson(const sys::TimeStatus& t) {
    return {
        {"synchronized", t.synchronized()},
        {"source", sys::toString(t.source)},
        {"rtc_present", t.rtcPresent},
    };
}

nlohmann::json toJson(const Event& e) {
    return std::visit(Overloaded{
                          [](const ChannelEvent& ev) -> nlohmann::json {
                              return {{"type", "channel"}, {"data", toJson(ev.state)}};
                          },
                          [](const RelayEvent& ev) -> nlohmann::json {
                              return {{"type", "relay"}, {"data", toJson(ev.state)}};
                          },
                          [](const AlarmEvent& ev) -> nlohmann::json {
                              return {{"type", "alarm"}, {"data", toJson(ev.alarm)}};
                          },
                          [](const RuleStateEvent& ev) -> nlohmann::json {
                              return {{"type", "rule_state"},
                                      {"data", {{"id", ev.ruleId}, {"state", ev.state}}}};
                          },
                      },
                      e);
}

}  // namespace destillator::api
