#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace computer_center::models
{
    enum class ProcessSort
    {
        Pid,
        User,
        Priority,
        Nice,
        Cpu,
        Memory,
        Res,
        Virtual,
        State,
        CpuTime,
        Command
    };

    struct ProcessInfo
    {
        std::int32_t pid{0};
        std::int32_t ppid{0};
        std::string user{"?"};
        std::string app;
        std::string command;
        char state{'?'};
        int priority{0};
        int nice{0};
        unsigned int threads{0};
        std::uint64_t cpuTicks{0};
        double cpuPercent{0.0};
        double memoryPercent{0.0};
        std::uint64_t rssKb{0};
        std::uint64_t virtualKb{0};
        std::uint64_t startTicks{0};
        bool kernelThread{false};
        bool isThread{false};
        bool accessible{true};
    };

    struct ProcessSnapshot
    {
        std::vector<ProcessInfo> processes;
        std::uint64_t totalMemoryKb{0};
        double elapsedSeconds{0.0};
        long clockTicks{0};
        int scanned{0};
        int hidden{0};
        bool available{false};
    };

    [[nodiscard]] double calculateProcessCpuPercent(std::uint64_t previousTicks, std::uint64_t currentTicks, double elapsedSeconds, long clockTicks) noexcept;

    struct ProcessDetails
    {
        std::int32_t pid{0};
        std::int32_t ppid{0};
        std::string user{"?"};
        std::string command;
        std::string exe;
        std::string cwd;
        std::string state;
        int priority{0};
        int nice{0};
        unsigned int threads{0};
        std::uint64_t rssKb{0};
        std::uint64_t virtualKb{0};
        std::uint64_t swapKb{0};
        std::uint64_t pssKb{0};
        bool pssAvailable{false};
        std::uint64_t cpuTicks{0};
        std::uint64_t startTicks{0};
        std::string startTime;
        std::string cpuTime;
        long openFds{-1};
        std::uint64_t ioReadBytes{0};
        std::uint64_t ioWriteBytes{0};
        bool ioAvailable{false};
        bool kernelThread{false};
    };
}
