#pragma once

#include "sysinfo/hardware.hpp"
#include <map>
#include <string>
#include <vector>

namespace computer_center::sysinfo
{
    // facts about a network interface that change rarely
    struct NetworkLink
    {
        std::string kind; // Wi-Fi, Ethernet, Bridge, ...
        std::string mac;
        int speedMbit = 0; // 0 = unknown
        std::vector<std::string> addresses; // IPv4 first, without link-local ones
    };

    // by interface name
    [[nodiscard]] std::map<std::string, NetworkLink> readNetworkLinks(const Roots& roots = {});
}
