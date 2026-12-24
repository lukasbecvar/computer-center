#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace computer_center::models
{
    struct NetCounters
    {
        std::string name;
        std::uint64_t rxBytes{0};
        std::uint64_t rxPackets{0};
        std::uint64_t rxErrors{0};
        std::uint64_t rxDropped{0};
        std::uint64_t txBytes{0};
        std::uint64_t txPackets{0};
        std::uint64_t txErrors{0};
        std::uint64_t txDropped{0};
    };

    struct NetInterface
    {
        std::string name;
        NetCounters counters;
        std::string operstate{"unknown"};
        bool up{false};
        bool loopback{false};
        bool virtualDevice{false};
        bool countersValid{true};
        double rxRate{0.0};
        double txRate{0.0};
        double rxPps{0.0};
        double txPps{0.0};
    };

    struct NetworkSnapshot
    {
        std::vector<NetInterface> interfaces;
        double elapsedSeconds{0.0};
        bool available{false};
    };

    [[nodiscard]] double counterRate(std::uint64_t previous, std::uint64_t current, double elapsedSeconds) noexcept;
    [[nodiscard]] std::uint64_t counterDelta(std::uint64_t previous, std::uint64_t current) noexcept;
}
