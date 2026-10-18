#include "core/types.hpp"

namespace destillator {

std::string_view toString(Quantity q) {
    switch (q) {
        case Quantity::Temperature:
            return "temperature";
        case Quantity::Pressure:
            return "pressure";
    }
    return "unknown";
}

std::string_view unitOf(Quantity q) {
    switch (q) {
        case Quantity::Temperature:
            return "°C";
        case Quantity::Pressure:
            return "hPa";
    }
    return "";
}

bool isPlausible(Quantity q, double value) {
    switch (q) {
        case Quantity::Temperature:
            return value >= -200.0 && value <= 850.0;
        case Quantity::Pressure:
            return value >= 300.0 && value <= 1100.0;
    }
    return false;
}

std::string_view toString(ChannelStatus s) {
    switch (s) {
        case ChannelStatus::Unknown:
            return "unknown";
        case ChannelStatus::Ok:
            return "ok";
        case ChannelStatus::Fault:
            return "fault";
    }
    return "unknown";
}

std::string_view toString(RelayMode m) {
    return m == RelayMode::Auto ? "auto" : "manual";
}

std::optional<RelayMode> relayModeFromString(std::string_view s) {
    if (s == "auto") {
        return RelayMode::Auto;
    }
    if (s == "manual") {
        return RelayMode::Manual;
    }
    return std::nullopt;
}

std::string_view toString(SwitchSource s) {
    switch (s) {
        case SwitchSource::Startup:
            return "startup";
        case SwitchSource::User:
            return "user";
        case SwitchSource::Rule:
            return "rule";
        case SwitchSource::Control:
            return "control";
        case SwitchSource::Safety:
            return "safety";
    }
    return "unknown";
}

std::string_view toString(Severity s) {
    switch (s) {
        case Severity::Info:
            return "info";
        case Severity::Warning:
            return "warning";
        case Severity::Critical:
            return "critical";
    }
    return "warning";
}

std::optional<Severity> severityFromString(std::string_view s) {
    if (s == "info") {
        return Severity::Info;
    }
    if (s == "warning") {
        return Severity::Warning;
    }
    if (s == "critical") {
        return Severity::Critical;
    }
    return std::nullopt;
}

std::int64_t toUnixMillis(SystemTime t) {
    return std::chrono::duration_cast<std::chrono::milliseconds>(t.time_since_epoch()).count();
}

SystemTime fromUnixMillis(std::int64_t ms) {
    return SystemTime{std::chrono::milliseconds{ms}};
}

}  // namespace destillator
