#pragma once

#include "sensors/sensor.hpp"
#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace computer_center
{
    // a temperature input or fan found on this machine together with the way to read it
    struct DiscoveredSensor
    {
        std::string id; // stable across reboots
        std::string name;
        SensorCategory category = SensorCategory::Other;
        std::string source;
        std::optional<double> warning; // limits of the device itself, if it has its own
        std::optional<double> critical;
        std::function<std::optional<double>()> read; // degrees Celsius, RPM of a fan
    };

    using SensorSource = std::function<std::vector<DiscoveredSensor>()>;

    // hwmon chips and thermal zones; zones already exposed by hwmon are left out
    [[nodiscard]] std::vector<DiscoveredSensor> discoverSysfsSensors(const std::string& sysRoot = "/sys");
    // NVIDIA GPUs through NVML; empty when the driver is missing
    [[nodiscard]] SensorSource makeNvidiaSensorSource();
    // appends a number to names used more than once
    void makeNamesUnique(std::vector<DiscoveredSensor>& sensors);
}
