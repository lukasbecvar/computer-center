#include "models/cpu.hpp"
#include "models/disk.hpp"
#include "models/memory.hpp"
#include "models/network.hpp"
#include "models/process.hpp"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string_view>

namespace computer_center::models
{
    std::uint64_t CpuTimes::total() const noexcept
    {
        return user + nice + system + idle + iowait + irq + softirq + steal;
    }

    std::uint64_t CpuTimes::busy() const noexcept
    {
        return user + nice + system + iowait + irq + softirq + steal;
    }

    CpuUsage calculateCpuUsage(const CpuTimes& previous, const CpuTimes& current) noexcept
    {
        const bool reset = current.user < previous.user || current.nice < previous.nice || current.system < previous.system || current.idle < previous.idle || current.iowait < previous.iowait || current.irq < previous.irq
            || current.softirq < previous.softirq || current.steal < previous.steal;
        if (reset)
        {
            return {};
        }

        const std::uint64_t totalDelta = current.total() - previous.total();
        if (totalDelta == 0)
        {
            return {};
        }
        const auto percent = [totalDelta](std::uint64_t delta)
        {
            return 100.0 * static_cast<double>(delta) / static_cast<double>(totalDelta);
        };

        CpuUsage usage;
        usage.user = percent(current.user - previous.user);
        usage.nice = percent(current.nice - previous.nice);
        usage.system = percent(current.system - previous.system);
        usage.iowait = percent(current.iowait - previous.iowait);
        usage.irq = percent(current.irq - previous.irq);
        usage.softirq = percent(current.softirq - previous.softirq);
        usage.steal = percent(current.steal - previous.steal);
        usage.idle = percent(current.idle - previous.idle);
        usage.total = std::clamp(100.0 - usage.idle, 0.0, 100.0);
        usage.valid = true;
        return usage;
    }

    std::uint64_t MemorySnapshot::reclaimableKb() const noexcept
    {
        return availableKb > freeKb ? availableKb - freeKb : 0;
    }

    std::uint64_t MemorySnapshot::cacheKb() const noexcept
    {
        return cachedKb + sreclaimableKb;
    }

    std::uint64_t MemorySnapshot::programsKb() const noexcept
    {
        const std::uint64_t other = freeKb + buffersKb + cacheKb();
        return totalKb > other ? totalKb - other : 0;
    }

    double counterRate(std::uint64_t previous, std::uint64_t current, double elapsedSeconds) noexcept
    {
        if (elapsedSeconds <= 0.0 || current < previous)
        {
            return 0.0;
        }
        return static_cast<double>(current - previous) / elapsedSeconds;
    }

    std::uint64_t counterDelta(std::uint64_t previous, std::uint64_t current) noexcept
    {
        return current >= previous ? current - previous : 0;
    }

    std::uint64_t DiskCounters::bytesRead() const noexcept
    {
        return sectorsRead * 512U;
    }

    std::uint64_t DiskCounters::bytesWritten() const noexcept
    {
        return sectorsWritten * 512U;
    }

    bool isVirtualDiskName(const std::string& name) noexcept
    {
        constexpr std::string_view prefixes[] = { "dm-", "md", "loop", "ram", "zram", "nbd", "rbd", "drbd", "fd", "sr", "bcache", "crypt", "vd"};
        for (const auto prefix : prefixes)
        {
            if (name.starts_with(prefix))
            {
                if (prefix == "sr" || prefix == "vd")
                {
                    return false;
                }
                return true;
            }
        }
        return false;
    }

    bool isPartitionName(const std::string& name) noexcept
    {
        if (name.empty())
        {
            return false;
        }
        if (name.starts_with("nvme") || name.starts_with("mmcblk"))
        {
            return name.find('p') != std::string::npos;
        }
        if (name.starts_with("hd") || name.starts_with("sd") || name.starts_with("vd") || name.starts_with("xvd"))
        {
            return std::isdigit(static_cast<unsigned char>(name.back())) != 0;
        }
        return false;
    }

    double calculateProcessCpuPercent(std::uint64_t previousTicks, std::uint64_t currentTicks, double elapsedSeconds, long clockTicks) noexcept
    {
        if (elapsedSeconds <= 0.0 || clockTicks <= 0 || currentTicks < previousTicks)
        {
            return 0.0;
        }
        const double delta = static_cast<double>(currentTicks - previousTicks);
        const double available = elapsedSeconds * static_cast<double>(clockTicks);
        if (available <= 0.0)
        {
            return 0.0;
        }
        return std::max(0.0, delta / available * 100.0);
    }
}
