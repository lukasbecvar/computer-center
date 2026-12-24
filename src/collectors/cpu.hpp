#pragma once

#include "models/cpu.hpp"
#include <chrono>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>

namespace computer_center::collectors
{
    class CpuCollector
    {
        public:
            CpuCollector();
            [[nodiscard]] models::CpuSnapshot collect();
            [[nodiscard]] static bool parseProcStat(std::string_view content, models::CpuTimes& aggregate, std::vector<models::CpuCoreSnapshot>& cores);
            [[nodiscard]] static std::optional<std::uint64_t> parseContextSwitches(std::string_view content);

        private:
            static void readFrequencies(std::vector<models::CpuCoreSnapshot>& cores);
            [[nodiscard]] static int countPhysicalCores(int fallback);
            static void readLoadAverage(double (&out)[3]);
            [[nodiscard]] static bool readTemperature(double& celsius);
            bool m_hasPrevious{false};
            models::CpuTimes m_previousAggregate;
            std::unordered_map<int, models::CpuTimes> m_previousCores;
            int m_physicalCores{0};
            std::uint64_t m_previousContextSwitches{0};
            std::chrono::steady_clock::time_point m_previousTime{};
    };
}
