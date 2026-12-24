#pragma once

#include <optional>
#include <string>
#include <vector>

namespace computer_center::models
{
    struct GpuInfo
    {
        int index{0};
        std::string name;
        std::string vendor;
        std::string provider;
        std::string pciId;
        std::string driverVersion;
        bool sleeping{false}; // runtime suspended; not queried, because that would wake it up
        std::optional<double> utilizationPercent;
        std::optional<double> memoryTotalMb;
        std::optional<double> memoryUsedMb;
        std::optional<double> temperatureC;
        std::optional<double> powerW;
        std::optional<double> powerLimitW;
        std::optional<double> coreClockMhz;
        std::optional<double> memoryClockMhz;
    };

    struct GpuSnapshot
    {
        std::vector<GpuInfo> devices;
        std::vector<std::string> providerStatus;
        bool enabled{false};
        bool available{false};
    };
}
