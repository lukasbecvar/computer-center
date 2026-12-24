#pragma once

#include "sysinfo/hardware.hpp"
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace computer_center::sysinfo
{
    struct OsInfo
    {
        std::string distro;
        std::string distroId;
        std::string kernel;
        std::string kernelBuild;
        std::string architecture;
        std::string hostname;
        std::string firmware; // UEFI or BIOS
        std::optional<bool> secureBoot;
        std::string init;
        std::string desktop;
        std::string session; // Wayland or X11
        std::string shell;
        std::string locale;
        std::string timezone;
        std::string kernelParameters;
        std::size_t modules = 0;
        std::string packages; // "2431 (dpkg)"
        std::uint64_t bootTime = 0;
    };

    [[nodiscard]] OsInfo readOs(const Roots& roots = {});

    // plain text summary for bug reports, without serial numbers, the host name and addresses on purpose
    [[nodiscard]] std::string buildReport(const OsInfo& os, const HardwareInfo& hardware, const std::vector<MemoryModule>& modules, const std::vector<std::pair<std::string, std::string>>& disks, double uptimeSeconds);
}
