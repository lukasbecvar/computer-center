#include "collectors/memory.hpp"
#include "collectors/pressure.hpp"
#include "utils/fs.hpp"
#include "utils/parse.hpp"
#include <algorithm>
#include <string>
#include <string_view>
#include <unordered_map>

namespace computer_center::collectors
{
    models::MemorySnapshot MemoryCollector::parse(std::string_view content)
    {
        std::unordered_map<std::string, std::uint64_t> values;
        std::string_view text = content;
        while (!text.empty())
        {
            const auto line = utils::nextLine(text);
            const auto colon = line.find(':');
            if (colon == std::string_view::npos)
            {
                continue;
            }
            const auto key = utils::trim(line.substr(0, colon));
            auto rest = utils::trim(line.substr(colon + 1));
            const auto space = rest.find(' ');
            auto number = rest;
            if (space != std::string_view::npos)
            {
                number = rest.substr(0, space);
            }
            std::uint64_t value = 0;
            if (!utils::parseU64(number, value))
            {
                continue;
            }
            values.emplace(std::string(key), value);
        }

        const auto get = [&values](const char* key) -> std::uint64_t
        {
            const auto it = values.find(key);
            return it == values.end() ? 0 : it->second;
        };

        models::MemorySnapshot snapshot;
        snapshot.totalKb = get("MemTotal");
        if (snapshot.totalKb == 0)
        {
            return snapshot;
        }
        snapshot.freeKb = get("MemFree");
        snapshot.buffersKb = get("Buffers");
        snapshot.cachedKb = get("Cached");
        snapshot.sreclaimableKb = get("SReclaimable");
        snapshot.activeKb = get("Active");
        snapshot.inactiveKb = get("Inactive");
        snapshot.swapTotalKb = get("SwapTotal");
        snapshot.swapFreeKb = get("SwapFree");
        snapshot.availableKb = get("MemAvailable");
        if (snapshot.availableKb == 0)
        {
            snapshot.availableKb = snapshot.freeKb + snapshot.buffersKb + snapshot.cachedKb + snapshot.sreclaimableKb;
        }
        snapshot.availableKb = std::min(snapshot.availableKb, snapshot.totalKb);
        snapshot.usedKb = snapshot.totalKb - snapshot.availableKb;
        snapshot.usedPercent = 100.0 * static_cast<double>(snapshot.usedKb) / static_cast<double>(snapshot.totalKb);

        if (snapshot.swapTotalKb > 0)
        {
            const std::uint64_t swapUsed = snapshot.swapTotalKb > snapshot.swapFreeKb ? snapshot.swapTotalKb - snapshot.swapFreeKb : 0;
            snapshot.swapUsedPercent = 100.0 * static_cast<double>(swapUsed) / static_cast<double>(snapshot.swapTotalKb);
        }
        snapshot.available = true;
        return snapshot;
    }

    models::MemorySnapshot MemoryCollector::collect() const
    {
        auto content = utils::readFile("/proc/meminfo", 256U * 1024U);
        if (!content.has_value())
        {
            return {};
        }
        auto snapshot = parse(*content);
        snapshot.pressure = readPressure("/proc/pressure/memory");
        return snapshot;
    }
}
