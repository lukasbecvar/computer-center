#pragma once

#include "models/disk.hpp"
#include <chrono>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace computer_center::collectors
{
    struct DiskCollectorConfig
    {
        bool showPartitions{false};
        bool showVirtualDevices{false};
    };

    struct MountEntry
    {
        std::string device;
        std::string mountpoint;
        std::string fsType;
    };

    class DiskCollector
    {
        public:
            [[nodiscard]] models::DiskSnapshot collect(const DiskCollectorConfig& config);
            [[nodiscard]] static std::vector<models::DiskCounters> parseDiskStats(std::string_view content);
            [[nodiscard]] static std::vector<MountEntry> parseMounts(std::string_view content);
            [[nodiscard]] static std::vector<models::DiskCounters> selectDevices(const std::vector<models::DiskCounters>& all, const DiskCollectorConfig& config, const std::unordered_set<std::string>& virtualNames,
                const std::unordered_set<std::string>& partitionNames);

        private:
            struct Meta
            {
                bool virtualDevice{false};
                bool partition{false};
                std::string parent;
                std::vector<std::string> slaves;
            };
            [[nodiscard]] static std::unordered_map<std::string, Meta> discoverMetadata();
            [[nodiscard]] static std::unordered_set<std::string> findDescendants(const std::unordered_map<std::string, Meta>& metadata, const std::vector<std::string>& roots);
            std::unordered_map<std::string, models::DiskCounters> m_previous;
            std::unordered_map<std::string, Meta> m_metadata;
            std::chrono::steady_clock::time_point m_lastSample{};
            bool m_hasPrevious{false};
            int m_metadataAge{0};
    };
}
