#pragma once

#include <chrono>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace destillator {

using SystemTime = std::chrono::system_clock::time_point;
using SteadyTime = std::chrono::steady_clock::time_point;
using Duration = std::chrono::steady_clock::duration;

enum class Quantity : std::uint8_t { Temperature, Pressure };

std::string_view toString(Quantity q);
std::string_view unitOf(Quantity q);
/// Physikalisch plausibler Bereich; Werte außerhalb gelten als Messfehler.
bool isPlausible(Quantity q, double value);

/// Eine Messgröße eines Sensors, z.B. "bmp280.pressure".
struct Channel {
    std::string id;
    std::string sensorId;
    std::string name;
    Quantity quantity{};
};

enum class ChannelStatus : std::uint8_t { Unknown, Ok, Fault };
std::string_view toString(ChannelStatus s);

struct ChannelState {
    Channel channel;
    ChannelStatus status = ChannelStatus::Unknown;
    std::optional<double> value;
    std::optional<SystemTime> updatedAt;
    std::string error;
};

enum class RelayMode : std::uint8_t { Auto, Manual };
std::string_view toString(RelayMode m);
std::optional<RelayMode> relayModeFromString(std::string_view s);

/// Wer einen Schaltvorgang ausgelöst hat.
enum class SwitchSource : std::uint8_t { Startup, User, Rule, Control, Safety };
std::string_view toString(SwitchSource s);

struct RelayState {
    std::string id;
    std::string name;
    bool on = false;
    RelayMode mode = RelayMode::Auto;
    SwitchSource lastSource = SwitchSource::Startup;
    std::optional<SystemTime> changedAt;
};

enum class Severity : std::uint8_t { Info, Warning, Critical };
std::string_view toString(Severity s);
std::optional<Severity> severityFromString(std::string_view s);

/// Unix-Zeit in Millisekunden (für JSON/Datenbank).
std::int64_t toUnixMillis(SystemTime t);
SystemTime fromUnixMillis(std::int64_t ms);

}  // namespace destillator
