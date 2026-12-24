#pragma once

#include "models/network.hpp"
#include <chrono>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace computer_center::collectors
{
    struct NetworkCollectorConfig
    {
        bool includeLoopback{true};
        bool includeVirtual{true};
    };

    class NetworkCollector
    {
        public:
            [[nodiscard]] models::NetworkSnapshot collect(const NetworkCollectorConfig& config);
            [[nodiscard]] static std::vector<models::NetCounters> parseProcNetDev(std::string_view content);

        private:
            std::unordered_map<std::string, models::NetCounters> m_previous;
            std::chrono::steady_clock::time_point m_lastSample{};
            bool m_hasPrevious{false};
    };
}
