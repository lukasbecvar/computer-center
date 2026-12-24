#pragma once

#include "models/pressure.hpp"
#include <cstdint>

namespace computer_center::models
{
    struct MemorySnapshot
    {
        std::uint64_t totalKb{0};
        std::uint64_t freeKb{0};
        std::uint64_t availableKb{0};
        std::uint64_t buffersKb{0};
        std::uint64_t cachedKb{0};
        std::uint64_t sreclaimableKb{0};
        std::uint64_t activeKb{0};
        std::uint64_t inactiveKb{0};
        std::uint64_t swapTotalKb{0};
        std::uint64_t swapFreeKb{0};
        std::uint64_t usedKb{0};
        double usedPercent{0.0};
        double swapUsedPercent{0.0};
        PressureInfo pressure;
        bool available{false};
        [[nodiscard]] std::uint64_t reclaimableKb() const noexcept;
        // page cache including reclaimable slab, as reported by free(1)
        [[nodiscard]] std::uint64_t cacheKb() const noexcept;
        // memory that is neither free nor cache: programs and the kernel itself
        [[nodiscard]] std::uint64_t programsKb() const noexcept;
    };
}
