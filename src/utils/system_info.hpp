#pragma once

#include <cstdint>
#include <string>

namespace computer_center::utils
{
    struct SystemInfo
    {
        std::string hostname{"unknown"};
        std::string distro{"Linux"};
        std::string kernel{"unknown"};
        std::string architecture;
        double uptimeSeconds{0.0};
        std::uint64_t bootTimeEpoch{0};
    };
    [[nodiscard]] SystemInfo gatherSystemInfo();
    [[nodiscard]] double readUptimeSeconds();
    [[nodiscard]] std::uint64_t readBootTimeEpoch();
}
