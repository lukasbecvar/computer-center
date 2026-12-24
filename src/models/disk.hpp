#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace computer_center::models
{
    struct DiskCounters
    {
        std::string name;
        std::uint64_t readsCompleted{0};
        std::uint64_t readsMerged{0};
        std::uint64_t sectorsRead{0};
        std::uint64_t readMs{0};
        std::uint64_t writesCompleted{0};
        std::uint64_t writesMerged{0};
        std::uint64_t sectorsWritten{0};
        std::uint64_t writeMs{0};
        std::uint64_t ioInProgress{0};
        std::uint64_t ioTicksMs{0};
        std::uint64_t weightedIoMs{0};
        [[nodiscard]] std::uint64_t bytesRead() const noexcept;
        [[nodiscard]] std::uint64_t bytesWritten() const noexcept;
    };

    struct DiskDevice
    {
        std::string name;
        DiskCounters counters;
        bool virtualDevice{false};
        bool partition{false};
        bool countersValid{true};
        double readRate{0.0};
        double writeRate{0.0};
        double readIops{0.0};
        double writeIops{0.0};
        double busyPercent{0.0};
        bool busyAvailable{false};
        std::uint64_t spaceTotalBytes{0};
        std::uint64_t spaceUsedBytes{0};
        double spacePercent{0.0};
        bool spaceAvailable{false};
    };

    struct DiskSnapshot
    {
        std::vector<DiskDevice> devices;
        double elapsedSeconds{0.0};
        bool available{false};
    };

    [[nodiscard]] bool isVirtualDiskName(const std::string& name) noexcept;
    [[nodiscard]] bool isPartitionName(const std::string& name) noexcept;
}
