// facts about network interfaces
#include "sysinfo/links.hpp"
#include "temp_dir.hpp"
#include <gtest/gtest.h>

using namespace computer_center;

TEST(Links, ReadsKindSpeedAndLoopbackAddress)
{
    const TempDir root;
    root.write("class/net/lo/type", "772\n");
    root.write("class/net/eth0/type", "1\n");
    root.write("class/net/eth0/device/vendor", "0x10ec\n");
    root.write("class/net/eth0/speed", "2500\n");
    root.write("class/net/eth0/address", "00:11:22:33:44:55\n");
    root.write("class/net/eth1/type", "1\n");
    root.write("class/net/eth1/device/vendor", "0x10ec\n");
    root.write("class/net/eth1/speed", "-1\n"); // no cable
    root.write("class/net/wlan0/type", "1\n");
    root.write("class/net/wlan0/phy80211/name", "phy0\n");
    sysinfo::Roots roots;
    roots.sys = root.str();
    const auto links = sysinfo::readNetworkLinks(roots);
    ASSERT_EQ(links.size(), 4U);
    EXPECT_EQ(links.at("eth0").kind, "Ethernet");
    EXPECT_EQ(links.at("eth0").speedMbit, 2500);
    EXPECT_EQ(links.at("eth0").mac, "00:11:22:33:44:55");
    EXPECT_EQ(links.at("eth1").speedMbit, 0);
    EXPECT_EQ(links.at("wlan0").kind, "Wi-Fi");
    EXPECT_EQ(links.at("lo").kind, "Loopback");
}
