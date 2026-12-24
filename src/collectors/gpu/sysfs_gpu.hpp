#pragma once

#include <optional>
#include <string>
#include <vector>

namespace computer_center::collectors::gpu::sysfs
{
    struct DrmCard
    {
        std::string cardName;
        std::string cardPath;
        std::string devicePath;
        std::string vendorId;
        std::string deviceId;
        std::string driver;
        std::string pciId;
        std::string pciSlot;
    };

    [[nodiscard]] std::vector<DrmCard> scanDrmCards();
    [[nodiscard]] std::optional<std::string> readString(const std::string& path);
    [[nodiscard]] std::optional<double> readDouble(const std::string& path);
    [[nodiscard]] std::optional<double> readHwmonScaled(const std::string& devicePath, const std::vector<std::string>& names, double scale);
    [[nodiscard]] std::optional<double> readTemperatureC(const std::string& devicePath);
    [[nodiscard]] std::optional<double> readPowerW(const std::string& devicePath);
    [[nodiscard]] std::optional<double> readGpuBusyPercent(const std::string& devicePath);
    [[nodiscard]] std::optional<double> readActiveDpmClockMhz(const std::string& path);
    [[nodiscard]] std::optional<double> readClockMhz(const std::string& path);
    [[nodiscard]] std::string cardLabel(const DrmCard& card, const char* vendor);
}
