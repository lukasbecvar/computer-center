#pragma once

#include "models/pressure.hpp"
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace computer_center::models
{
    struct CpuTimes
    {
        std::uint64_t user{0};
        std::uint64_t nice{0};
        std::uint64_t system{0};
        std::uint64_t idle{0};
        std::uint64_t iowait{0};
        std::uint64_t irq{0};
        std::uint64_t softirq{0};
        std::uint64_t steal{0};
        std::uint64_t guest{0};
        std::uint64_t guestNice{0};
        [[nodiscard]] std::uint64_t total() const noexcept;
        [[nodiscard]] std::uint64_t busy() const noexcept;
    };

    struct CpuUsage
    {
        double user{0.0};
        double nice{0.0};
        double system{0.0};
        double iowait{0.0};
        double irq{0.0};
        double softirq{0.0};
        double steal{0.0};
        double idle{0.0};
        double total{0.0};
        bool valid{false};
    };

    struct CpuCoreSnapshot
    {
        int index{0};
        CpuTimes times;
        CpuUsage usage;
        double frequencyMhz{0.0};
    };

    struct CpuSnapshot
    {
        CpuTimes aggregate;
        CpuUsage usage;
        std::vector<CpuCoreSnapshot> cores;
        double loadAverage[3]{0.0, 0.0, 0.0};
        int physicalCores{0};
        int logicalCores{0};
        double averageFrequencyMhz{0.0};
        double temperatureC{0.0};
        bool temperatureAvailable{false};
        double contextSwitchRate{0.0};
        bool contextSwitchesAvailable{false};
        PressureInfo pressure;
        bool available{false};
    };

    [[nodiscard]] CpuUsage calculateCpuUsage(const CpuTimes& previous, const CpuTimes& current) noexcept;
}
