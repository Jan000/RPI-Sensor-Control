#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>

#include "system/wifi_supervisor.hpp"

using namespace destillator;
using namespace destillator::sys;
using namespace std::chrono_literals;

namespace {

/// Steuerbares Netzwerk: verhält sich wie NetworkManager mit einem Stick, der im
/// Hotspot-Betrieb weder suchen noch verbinden kann.
class FakeNetwork final : public Network {
public:
    NetworkStatus status() override {
        NetworkStatus s;
        s.wifiAvailable = adapter;
        s.apActive = apActive;
        s.wifiConnected = !connected.empty() && !apActive;
        s.wifiSsid = connected;
        return s;
    }
    std::vector<WifiNetwork> networks(bool /*rescan*/) override {
        if (apActive) {
            return {};
        }
        return {{.ssid = "Werkstatt", .signal = 70, .secured = true}};
    }
    void connect(const std::string& ssid, const std::string& password) override {
        ++connectCalls;
        if (apActive) {
            throw NetworkError("nicht in Reichweite");
        }
        if (password != "richtig123") {
            throw NetworkError("Passwort prüfen");
        }
        connected = ssid;
        known = true;
    }
    void forget(const std::string& /*ssid*/) override { known = false; }
    bool hasKnownNetworks() override { return known; }
    void startAccessPoint(const AccessPointConfig& /*config*/) override {
        apActive = true;
        ++apStarts;
    }
    void stopAccessPoint() override { apActive = false; }

    bool adapter = true;
    bool apActive = false;
    bool known = false;
    std::string connected;
    int apStarts = 0;
    int connectCalls = 0;
};

class WifiSupervisorTest : public ::testing::Test {
protected:
    WifiSupervisorTest()
        : sup(net, {.apEnabled = true, .ap = {"Destillator-TEST", "geheim1234"}}) {}

    void runFor(Duration d) {
        const auto end = now + d;
        while (now < end) {
            now += 10s;
            sup.tick(now);
        }
    }

    FakeNetwork net;
    SteadyTime now{};
    WifiSupervisor sup;
};

TEST_F(WifiSupervisorTest, StartsAccessPointAfterDelayWithoutWifi) {
    runFor(50s);
    EXPECT_FALSE(net.apActive);
    runFor(20s);
    EXPECT_TRUE(net.apActive);
    EXPECT_TRUE(sup.status().apActive);
}

TEST_F(WifiSupervisorTest, NoAccessPointWhileConnected) {
    net.connected = "Werkstatt";
    runFor(10min);
    EXPECT_EQ(net.apStarts, 0);
}

TEST_F(WifiSupervisorTest, NoAccessPointWithoutAdapter) {
    net.adapter = false;
    runFor(10min);
    EXPECT_EQ(net.apStarts, 0);
}

TEST_F(WifiSupervisorTest, CachedNetworksDuringAccessPoint) {
    runFor(2min);
    ASSERT_TRUE(net.apActive);
    const auto list = sup.networks(true);
    ASSERT_EQ(list.size(), 1U);
    EXPECT_EQ(list[0].ssid, "Werkstatt");
}

TEST_F(WifiSupervisorTest, ConnectStopsAccessPoint) {
    runFor(2min);
    ASSERT_TRUE(net.apActive);
    sup.connect("Werkstatt", "richtig123", now);
    EXPECT_FALSE(net.apActive);
    EXPECT_TRUE(sup.status().wifiConnected);
    ASSERT_TRUE(sup.lastConnect());
    EXPECT_TRUE(sup.lastConnect()->ok);
    runFor(10min);
    EXPECT_FALSE(net.apActive);
}

TEST_F(WifiSupervisorTest, FailedConnectRestartsAccessPoint) {
    runFor(2min);
    EXPECT_THROW(sup.connect("Werkstatt", "falsch", now), NetworkError);
    EXPECT_TRUE(net.apActive);
    EXPECT_EQ(net.apStarts, 2);
    ASSERT_TRUE(sup.lastConnect());
    EXPECT_FALSE(sup.lastConnect()->ok);
}

TEST_F(WifiSupervisorTest, RetriesKnownNetworksWhenIdle) {
    net.known = true;  // Profil vorhanden, Netz aber nicht erreichbar
    runFor(2min);
    ASSERT_TRUE(net.apActive);
    runFor(5min);
    EXPECT_FALSE(net.apActive);  // pausiert, damit Autoconnect es versuchen kann
    runFor(70s);
    EXPECT_TRUE(net.apActive);  // nicht gefunden → Hotspot wieder da
}

TEST_F(WifiSupervisorTest, NoRetryWhileSomeoneUsesAccessPoint) {
    net.known = true;
    runFor(2min);
    for (int i = 0; i < 10; ++i) {
        sup.noteActivity(now);
        runFor(1min);
    }
    EXPECT_TRUE(net.apActive);
}

TEST_F(WifiSupervisorTest, ManualStopSuppressesUntilConnected) {
    runFor(2min);
    sup.setAccessPoint(false, now);
    runFor(10min);
    EXPECT_FALSE(net.apActive);
    sup.setAccessPoint(true, now);
    EXPECT_TRUE(net.apActive);
}

TEST(DefaultSsid, UsesMachineId) {
    const auto path = std::filesystem::temp_directory_path() / "destillator-machine-id";
    std::ofstream{path} << "13efd500d6374553b009a3ddd874f765\n";
    EXPECT_EQ(defaultAccessPointSsid(path), "Destillator-13EF");
    std::filesystem::remove(path);
    EXPECT_EQ(defaultAccessPointSsid(path), "Destillator");
}

}  // namespace
