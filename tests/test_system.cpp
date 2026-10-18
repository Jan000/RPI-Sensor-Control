#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>

#include "system/network.hpp"
#include "system/time_status.hpp"

using namespace destillator::sys;

namespace {

class TimeStatusTest : public ::testing::Test {
protected:
    TimeStatusTest() : dir_(std::filesystem::temp_directory_path() / "destillator-time-test") {
        std::filesystem::remove_all(dir_);
        std::filesystem::create_directories(dir_);
    }
    ~TimeStatusTest() override { std::filesystem::remove_all(dir_); }
    TimeStatusTest(const TimeStatusTest&) = delete;
    TimeStatusTest& operator=(const TimeStatusTest&) = delete;
    TimeStatusTest(TimeStatusTest&&) = delete;
    TimeStatusTest& operator=(TimeStatusTest&&) = delete;

    void touch(const char* name) const { std::ofstream{dir_ / name}; }
    [[nodiscard]] TimeStatus read() const { return readTimeStatus(dir_ / "synced", dir_ / "rtc0"); }

private:
    std::filesystem::path dir_;
};

TEST_F(TimeStatusTest, LocalClockWithoutNtpOrRtc) {
    const auto s = read();
    EXPECT_EQ(s.source, TimeSource::Local);
    EXPECT_FALSE(s.synchronized());
}

TEST_F(TimeStatusTest, RtcWithoutNtpIsNotSynchronized) {
    touch("rtc0");
    const auto s = read();
    EXPECT_EQ(s.source, TimeSource::Rtc);
    EXPECT_TRUE(s.rtcPresent);
    EXPECT_FALSE(s.synchronized());
}

TEST_F(TimeStatusTest, NtpWins) {
    touch("rtc0");
    touch("synced");
    EXPECT_EQ(read().source, TimeSource::Ntp);
    EXPECT_TRUE(read().synchronized());
}

TEST(MockNetwork, ConnectRequiresCorrectPassword) {
    auto net = createMockNetwork();
    EXPECT_THROW(net->connect("Werkstatt", "falsch123"), NetworkError);
    net->connect("Werkstatt", "geheim123");
    const auto s = net->status();
    EXPECT_TRUE(s.wifiConnected);
    EXPECT_EQ(s.wifiSsid, "Werkstatt");
    EXPECT_TRUE(net->networks(false).front().active);
    net->forget("Werkstatt");
    EXPECT_FALSE(net->status().wifiConnected);
}

}  // namespace
