#include "core/config.hpp"

#include <gtest/gtest.h>

using namespace destillator;

namespace {

constexpr std::string_view kValid = R"toml(
[server]
port = 9000

[hal]
backend = "mock"

[[sensors]]
id = "pt100_1"
name = "Kolonne"
driver = "max31865"
[sensors.options]
cs_pin = 8

[[relays]]
id = "relay_1"
name = "Kühlwasser"
pin = 17
active_high = false
)toml";

TEST(Config, ParsesValidFile) {
    const auto c = parseConfig(kValid);
    EXPECT_EQ(c.server.port, 9000);
    EXPECT_EQ(c.hal.backend, HalConfig::Backend::Mock);
    ASSERT_EQ(c.sensors.size(), 1U);
    EXPECT_EQ(c.sensors[0].options["cs_pin"].value<int64_t>(), 8);
    ASSERT_EQ(c.relays.size(), 1U);
    EXPECT_FALSE(c.relays[0].activeHigh);
}

TEST(Config, RejectsDuplicateRelayPins) {
    constexpr std::string_view kToml = R"toml(
[[relays]]
id = "a"
name = "A"
pin = 17
[[relays]]
id = "b"
name = "B"
pin = 17
)toml";
    EXPECT_THROW(parseConfig(kToml), ConfigError);
}

TEST(Config, RejectsInvalidId) {
    constexpr std::string_view kToml = R"toml(
[[sensors]]
id = "Bad-Id"
name = "x"
driver = "bmp280"
)toml";
    EXPECT_THROW(parseConfig(kToml), ConfigError);
}

TEST(Config, NtfyRequiresTopic) {
    EXPECT_THROW(parseConfig("[notify.ntfy]\nenabled = true\n"), ConfigError);
}

}  // namespace
