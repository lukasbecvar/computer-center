#pragma once

#include "models/process.hpp"
#include <chrono>
#include <memory>
#include <string>
#include <string_view>
#include <unordered_map>

namespace computer_center::collectors
{
    struct ProcessCollectorConfig
    {
        bool showThreads{false};
        bool showKernelThreads{true};
    };

    class ProcessCollector
    {
        public:
            ProcessCollector();
            [[nodiscard]] std::shared_ptr<models::ProcessSnapshot> collect(const ProcessCollectorConfig& config);
            struct RawStat
            {
                std::int32_t pid{0};
                std::string comm;
                char state{'?'};
                std::int32_t ppid{0};
                std::uint64_t utime{0};
                std::uint64_t stime{0};
                std::int64_t priority{0};
                std::int64_t nice{0};
                std::int64_t threads{0};
                std::uint64_t starttime{0};
                std::uint64_t vsizeBytes{0};
                std::int64_t rssPages{0};
                std::uint64_t flags{0};
            };
            [[nodiscard]] static bool parseStat(std::string_view content, RawStat& out);
            [[nodiscard]] static std::shared_ptr<models::ProcessDetails> readDetails(std::int32_t pid);

        private:
            struct Previous
            {
                std::uint64_t ticks{0};
                std::uint64_t starttime{0};
            };
            [[nodiscard]] std::string lookupUser(std::uint32_t uid);
            [[nodiscard]] models::ProcessInfo buildProcess(const RawStat& stat, std::uint32_t uid, bool isThread, const models::ProcessInfo* parent, std::uint64_t totalMemoryKb, double elapsedSeconds,
                const std::unordered_map<std::int32_t, Previous>& oldPrevious, std::unordered_map<std::int32_t, Previous>& nextPrevious);
            void addThreads(std::int32_t pid, const models::ProcessInfo& parent, std::vector<models::ProcessInfo>& out, double elapsedSeconds, bool showKernelThreads, bool havePrevious, const std::unordered_map<std::int32_t, Previous>& oldPrevious,
                std::unordered_map<std::int32_t, Previous>& nextPrevious) const;
            std::unordered_map<std::int32_t, Previous> m_previous;
            std::unordered_map<std::uint32_t, std::string> m_userCache;
            std::chrono::steady_clock::time_point m_lastCollect{};
            bool m_hasPrevious{false};
            long m_clockTicks{0};
            long m_pageSize{4096};
    };
}
