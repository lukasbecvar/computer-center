#include "collectors/network.hpp"
#include "utils/fs.hpp"
#include "utils/parse.hpp"
#include <algorithm>
#include <cstdlib>
#include <string>
#include <vector>

namespace computer_center::collectors
{
    namespace
    {
        constexpr unsigned int kIffUp = 0x1U;
        bool readInterfaceFlags(const std::string& name, unsigned int& flags)
        {
            auto value = utils::readTrimmedFile("/sys/class/net/" + name + "/flags");
            if (!value.has_value())
            {
                return false;
            }
            char* end = nullptr;
            const unsigned long parsed = std::strtoul(value->c_str(), &end, 0);
            if (end == value->c_str())
            {
                return false;
            }
            flags = static_cast<unsigned int>(parsed);
            return true;
        }

        bool isVirtualInterface(const std::string& name)
        {
            if (name == "lo")
            {
                return false;
            }
            if (name.starts_with("veth") || name.starts_with("docker") || name.starts_with("br-") || name.starts_with("virbr") || name.starts_with("tun") || name.starts_with("tap") || name.starts_with("wg") || name.starts_with("tailscale")
                || name.starts_with("zt") || name.starts_with("vxlan") || name.starts_with("dummy") || name.starts_with("ifb") || name.starts_with("bond"))
            {
                return true;
            }
            return !utils::pathExists("/sys/class/net/" + name + "/device");
        }
    }

    std::vector<models::NetCounters> NetworkCollector::parseProcNetDev(std::string_view content)
    {
        std::vector<models::NetCounters> result;
        std::string_view text = content;
        int lineNumber = 0;
        while (!text.empty())
        {
            auto line = utils::nextLine(text);
            ++lineNumber;
            if (lineNumber <= 2)
            {
                continue;
            }
            const auto colon = line.find(':');
            if (colon == std::string_view::npos)
            {
                continue;
            }
            models::NetCounters counters;
            counters.name = std::string(utils::trim(line.substr(0, colon)));
            if (counters.name.empty())
            {
                continue;
            }
            const auto fields = utils::splitWhitespace(line.substr(colon + 1));
            if (fields.size() < 16)
            {
                continue;
            }
            const auto parse = [&fields](std::size_t index, std::uint64_t& target)
            {
                return utils::parseU64(fields[index], target);
            };
            if (!parse(0, counters.rxBytes) || !parse(1, counters.rxPackets) || !parse(2, counters.rxErrors) || !parse(3, counters.rxDropped) || !parse(8, counters.txBytes) || !parse(9, counters.txPackets) || !parse(10, counters.txErrors)
                || !parse(11, counters.txDropped))
            {
                continue;
            }
            result.push_back(std::move(counters));
        }
        return result;
    }

    models::NetworkSnapshot NetworkCollector::collect(const NetworkCollectorConfig& config)
    {
        models::NetworkSnapshot snapshot;
        auto content = utils::readFile("/proc/net/dev", 512U * 1024U);
        if (!content.has_value())
        {
            return snapshot;
        }
        auto current = parseProcNetDev(*content);
        if (current.empty())
        {
            return snapshot;
        }

        const auto now = std::chrono::steady_clock::now();
        double elapsed = 0.0;
        if (m_hasPrevious)
        {
            elapsed = std::chrono::duration<double>(now - m_lastSample).count();
        }
        snapshot.elapsedSeconds = elapsed > 0.0 ? elapsed : 0.0;
        std::unordered_map<std::string, models::NetCounters> currentMap;
        currentMap.reserve(current.size());

        for (const auto& counters : current)
        {
            currentMap.emplace(counters.name, counters);
            const bool loopback = counters.name == "lo";
            if (loopback && !config.includeLoopback)
            {
                continue;
            }
            const bool virtualDevice = isVirtualInterface(counters.name);
            if (virtualDevice && !config.includeVirtual)
            {
                continue;
            }

            models::NetInterface interface;
            interface.name = counters.name;
            interface.counters = counters;
            interface.loopback = loopback;
            interface.virtualDevice = virtualDevice;

            auto state = utils::readTrimmedFile("/sys/class/net/" + counters.name + "/operstate");
            interface.operstate = state.value_or("unknown");
            unsigned int flags = 0;
            if (readInterfaceFlags(counters.name, flags))
            {
                interface.up = (flags & kIffUp) != 0;
            }
            else
            {
                interface.up = interface.operstate == "up";
            }
            if (interface.operstate == "down")
            {
                interface.up = false;
            }

            if (m_hasPrevious && elapsed > 0.0)
            {
                const auto previous = m_previous.find(counters.name);
                if (previous != m_previous.end())
                {
                    const auto& old = previous->second;
                    if (counters.rxBytes < old.rxBytes || counters.txBytes < old.txBytes || counters.rxPackets < old.rxPackets || counters.txPackets < old.txPackets)
                    {
                        interface.countersValid = false;
                    }
                    else
                    {
                        interface.rxRate = models::counterRate(old.rxBytes, counters.rxBytes, elapsed);
                        interface.txRate = models::counterRate(old.txBytes, counters.txBytes, elapsed);
                        interface.rxPps = models::counterRate(old.rxPackets, counters.rxPackets, elapsed);
                        interface.txPps = models::counterRate(old.txPackets, counters.txPackets, elapsed);
                    }
                }
            }
            snapshot.interfaces.push_back(std::move(interface));
        }

        m_previous = std::move(currentMap);
        m_lastSample = now;
        m_hasPrevious = true;
        snapshot.available = true;

        std::sort(snapshot.interfaces.begin(), snapshot.interfaces.end(), [](const models::NetInterface& a, const models::NetInterface& b)
        {
            if (a.virtualDevice != b.virtualDevice)
            {
                return !a.virtualDevice;
            }
            if (a.up != b.up)
            {
                return a.up;
            }
            return a.name < b.name;
        });
        return snapshot;
    }
}
