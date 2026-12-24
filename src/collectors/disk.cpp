#include "collectors/disk.hpp"
#include "models/network.hpp"
#include "utils/fs.hpp"
#include "utils/parse.hpp"
#include <algorithm>
#include <filesystem>
#include <stack>
#include <string>
#include <unordered_set>
#include <vector>
#include <sys/statvfs.h>

namespace computer_center::collectors
{
    namespace
    {
        constexpr double kSectorBytes = 512.0;

        std::string unescapeMountField(std::string_view value)
        {
            std::string result;
            result.reserve(value.size());
            for (std::size_t index = 0; index < value.size(); ++index)
            {
                if (value[index] == '\\' && index + 3 < value.size() && value[index + 1] >= '0' && value[index + 1] <= '7' && value[index + 2] >= '0' && value[index + 2] <= '7' && value[index + 3] >= '0' && value[index + 3] <= '7')
                {
                    const int code = (value[index + 1] - '0') * 64 + (value[index + 2] - '0') * 8 + (value[index + 3] - '0');
                    result.push_back(static_cast<char>(code));
                    index += 3;
                    continue;
                }
                result.push_back(value[index]);
            }
            return result;
        }

        bool isPseudoFilesystem(std::string_view fsType)
        {
            static const std::unordered_set<std::string_view> excluded =
            {
                "proc", "sysfs", "devtmpfs", "devpts", "tmpfs", "cgroup", "cgroup2", "pstore", "securityfs", "debugfs", "tracefs", "bpf", "mqueue", "hugetlbfs", "configfs", "fusectl", "autofs", "binfmt_misc", "rpc_pipefs", "nsfs", "overlay", "efivarfs",
                "ramfs", "rootfs", "selinuxfs"
            };
            return excluded.contains(fsType);
        }

        std::string normalizedDeviceName(const std::string& device)
        {
            std::string name = std::filesystem::path(device).filename().string();
            std::error_code error;
            const auto resolved = std::filesystem::canonical(device, error);
            if (!error && resolved.has_filename())
            {
                name = resolved.filename().string();
            }
            return name;
        }
    }

    std::vector<models::DiskCounters> DiskCollector::parseDiskStats(std::string_view content)
    {
        std::vector<models::DiskCounters> result;
        std::string_view text = content;
        while (!text.empty())
        {
            const auto line = utils::nextLine(text);
            const auto fields = utils::splitWhitespace(line);
            if (fields.size() < 14)
            {
                continue;
            }
            models::DiskCounters counters;
            counters.name = std::string(fields[2]);
            if (counters.name.empty())
            {
                continue;
            }
            bool ok = true;
            const auto parse = [&fields, &ok](std::size_t index, std::uint64_t& target)
            {
                if (!utils::parseU64(fields[index], target))
                {
                    ok = false;
                }
            };
            parse(3, counters.readsCompleted);
            parse(4, counters.readsMerged);
            parse(5, counters.sectorsRead);
            parse(6, counters.readMs);
            parse(7, counters.writesCompleted);
            parse(8, counters.writesMerged);
            parse(9, counters.sectorsWritten);
            parse(10, counters.writeMs);
            parse(11, counters.ioInProgress);
            parse(12, counters.ioTicksMs);
            parse(13, counters.weightedIoMs);
            if (ok)
            {
                result.push_back(std::move(counters));
            }
        }
        return result;
    }

    std::vector<MountEntry> DiskCollector::parseMounts(std::string_view content)
    {
        std::vector<MountEntry> result;
        std::string_view text = content;
        while (!text.empty())
        {
            const auto line = utils::nextLine(text);
            const auto fields = utils::splitWhitespace(line);
            if (fields.size() < 3)
            {
                continue;
            }
            MountEntry entry;
            entry.device = unescapeMountField(fields[0]);
            entry.mountpoint = unescapeMountField(fields[1]);
            entry.fsType = std::string(fields[2]);
            if (!entry.device.empty() && !entry.mountpoint.empty())
            {
                result.push_back(std::move(entry));
            }
        }
        return result;
    }

    std::vector<models::DiskCounters> DiskCollector::selectDevices(const std::vector<models::DiskCounters>& all, const DiskCollectorConfig& config, const std::unordered_set<std::string>& virtualNames, const std::unordered_set<std::string>& partitionNames)
    {
        std::vector<models::DiskCounters> result;
        for (const auto& device : all)
        {
            const bool isVirtual = virtualNames.contains(device.name) || models::isVirtualDiskName(device.name);
            const bool isPartition = partitionNames.contains(device.name) || models::isPartitionName(device.name);
            if (isPartition && !config.showPartitions)
            {
                continue;
            }
            if (isVirtual && !config.showVirtualDevices)
            {
                continue;
            }
            result.push_back(device);
        }
        return result;
    }

    std::unordered_set<std::string> DiskCollector::findDescendants(const std::unordered_map<std::string, Meta>& metadata, const std::vector<std::string>& roots)
    {
        std::unordered_set<std::string> descendants;
        std::vector<std::string> stack = roots;
        while (!stack.empty())
        {
            const std::string current = stack.back();
            stack.pop_back();
            const auto it = metadata.find(current);
            if (it == metadata.end())
            {
                continue;
            }
            for (const auto& slave : it->second.slaves)
            {
                if (descendants.insert(slave).second)
                {
                    stack.push_back(slave);
                }
            }
        }
        return descendants;
    }

    std::unordered_map<std::string, DiskCollector::Meta>DiskCollector::discoverMetadata()
    {
        std::unordered_map<std::string, Meta> metadata;
        std::error_code error;
        const std::filesystem::path base("/sys/class/block");
        std::filesystem::directory_iterator iterator(base, error);
        if (error)
        {
            return metadata;
        }
        const std::filesystem::directory_iterator end;
        for (; iterator != end; iterator.increment(error))
        {
            if (error)
            {
                break;
            }
            const std::string name = iterator->path().filename().string();
            Meta meta;
            meta.partition = utils::pathExists(iterator->path() / "partition");
            meta.virtualDevice = models::isVirtualDiskName(name);
            if (!meta.virtualDevice)
            {
                meta.virtualDevice = utils::pathExists(iterator->path() / "dm") || utils::pathExists(iterator->path() / "md");
            }
            if (!meta.virtualDevice && !meta.partition && !utils::pathExists(iterator->path() / "device"))
            {
                meta.virtualDevice = true;
            }
            if (meta.partition)
            {
                std::error_code canonicalError;
                const auto resolved = std::filesystem::canonical(iterator->path(), canonicalError);
                if (!canonicalError)
                {
                    meta.parent = resolved.parent_path().filename().string();
                }
                else if (auto link = utils::readSymlink(iterator->path().string()); link.has_value())
                {
                    const auto target = std::filesystem::path(*link).lexically_normal();
                    meta.parent = target.parent_path().filename().string();
                }
            }
            const auto slavesPath = iterator->path() / "slaves";
            std::error_code slavesError;
            std::filesystem::directory_iterator slaves(slavesPath, slavesError);
            if (!slavesError)
            {
                const std::filesystem::directory_iterator slavesEnd;
                for (; slaves != slavesEnd; slaves.increment(slavesError))
                {
                    if (slavesError)
                    {
                        break;
                    }
                    meta.slaves.push_back(slaves->path().filename().string());
                }
            }
            metadata.emplace(name, std::move(meta));
        }
        for (auto& [name, meta] : metadata)
        {
            (void)name;
            if (meta.partition && !meta.parent.empty())
            {
                const auto parent = metadata.find(meta.parent);
                if (parent != metadata.end() && parent->second.virtualDevice)
                {
                    meta.virtualDevice = true;
                }
            }
        }
        return metadata;
    }

    models::DiskSnapshot DiskCollector::collect(const DiskCollectorConfig& config)
    {
        models::DiskSnapshot snapshot;
        auto content = utils::readFile("/proc/diskstats", 1024U * 1024U);
        if (!content.has_value())
        {
            return snapshot;
        }
        const auto current = parseDiskStats(*content);

        if (m_metadata.empty() || ++m_metadataAge >= 5)
        {
            m_metadata = discoverMetadata();
            m_metadataAge = 0;
        }

        const auto now = std::chrono::steady_clock::now();
        double elapsed = 0.0;
        if (m_hasPrevious)
        {
            elapsed = std::chrono::duration<double>(now - m_lastSample).count();
        }

        const auto isVirtual = [this](const std::string& name)
        {
            const auto it = m_metadata.find(name);
            return (it != m_metadata.end() && it->second.virtualDevice) || models::isVirtualDiskName(name);
        };
        const auto isPartition = [this](const std::string& name)
        {
            const auto it = m_metadata.find(name);
            return (it != m_metadata.end() && it->second.partition) || models::isPartitionName(name);
        };
        const auto parentOf = [this](const std::string& name) -> std::string
        {
            const auto it = m_metadata.find(name);
            return it != m_metadata.end() ? it->second.parent : std::string();
        };

        std::unordered_map<std::string, models::DiskCounters> byName;
        byName.reserve(current.size());
        std::unordered_set<std::string> selected;
        for (const auto& counters : current)
        {
            byName.emplace(counters.name, counters);
            selected.insert(counters.name);
        }

        for (const auto& [name, counters] : byName)
        {
            (void)counters;
            if (!isPartition(name))
            {
                continue;
            }
            if (!config.showPartitions)
            {
                selected.erase(name);
                continue;
            }
            const std::string parent = parentOf(name);
            if (!parent.empty())
            {
                if (isVirtual(parent) && !config.showVirtualDevices)
                {
                    selected.erase(name);
                }
                else
                {
                    selected.erase(parent);
                }
            }
        }

        if (!config.showVirtualDevices)
        {
            for (const auto& [name, counters] : byName)
            {
                (void)counters;
                if (isVirtual(name))
                {
                    selected.erase(name);
                }
            }
        }
        else
        {
            std::vector<std::string> virtualRoots;
            for (const auto& name : selected)
            {
                if (isVirtual(name))
                {
                    virtualRoots.push_back(name);
                }
            }
            const auto descendants = findDescendants(m_metadata, virtualRoots);
            for (const auto& descendant : descendants)
            {
                selected.erase(descendant);
                const std::string parent = parentOf(descendant);
                if (!parent.empty())
                {
                    selected.erase(parent);
                }
            }
        }

        std::unordered_map<std::string, models::DiskCounters> currentMap;
        currentMap.reserve(current.size());

        struct SpaceUsage
        {
            std::uint64_t total{0};
            std::uint64_t used{0};
        };
        std::unordered_map<std::string, SpaceUsage> spaceByDevice;

        const auto resolveSelected = [this, &selected](const std::string& name) -> std::string
        {
            const auto climb = [this, &selected](std::string candidate) -> std::string
            {
                for (int depth = 0; depth < 8; ++depth)
                {
                    if (selected.contains(candidate))
                    {
                        return candidate;
                    }
                    const auto it = m_metadata.find(candidate);
                    if (it == m_metadata.end() || it->second.parent.empty())
                    {
                        break;
                    }
                    candidate = it->second.parent;
                }
                return {};
            };
            const std::string direct = climb(name);
            if (!direct.empty())
            {
                return direct;
            }
            for (const auto& descendant : findDescendants(m_metadata, {name}))
            {
                const std::string resolved = climb(descendant);
                if (!resolved.empty())
                {
                    return resolved;
                }
            }
            return {};
        };

        if (const auto mounts = utils::readFile("/proc/self/mounts", 1024U * 1024U); mounts.has_value())
        {
            std::unordered_set<std::string> seenDevices;
            for (const auto& mount : parseMounts(*mounts))
            {
                if (isPseudoFilesystem(mount.fsType))
                {
                    continue;
                }
                if (mount.device.rfind(std::string_view("/dev/"), 0) != 0)
                {
                    continue;
                }
                const std::string name = normalizedDeviceName(mount.device);
                if (name.empty() || !seenDevices.insert(name).second)
                {
                    continue;
                }
                const std::string target = resolveSelected(name);
                if (target.empty())
                {
                    continue;
                }
                struct statvfs stats{};
                if (::statvfs(mount.mountpoint.c_str(), &stats) != 0)
                {
                    continue;
                }
                const std::uint64_t fragment = stats.f_frsize > 0 ? stats.f_frsize : stats.f_bsize;
                const std::uint64_t total = static_cast<std::uint64_t>(stats.f_blocks) * fragment;
                const std::uint64_t freeBytes = static_cast<std::uint64_t>(stats.f_bfree) * fragment;
                if (total == 0)
                {
                    continue;
                }
                auto& usage = spaceByDevice[target];
                usage.total += total;
                usage.used += total > freeBytes ? total - freeBytes : 0;
            }
        }

        for (const auto& counters : current)
        {
            currentMap.emplace(counters.name, counters);
            if (!selected.contains(counters.name))
            {
                continue;
            }

            models::DiskDevice device;
            device.name = counters.name;
            device.counters = counters;
            device.virtualDevice = isVirtual(counters.name);
            device.partition = isPartition(counters.name);

            const auto space = spaceByDevice.find(counters.name);
            if (space != spaceByDevice.end() && space->second.total > 0)
            {
                device.spaceTotalBytes = space->second.total;
                device.spaceUsedBytes = space->second.used;
                device.spacePercent = std::clamp(static_cast<double>(space->second.used) / static_cast<double>(space->second.total) * 100.0, 0.0, 100.0);
                device.spaceAvailable = true;
            }

            if (m_hasPrevious && elapsed > 0.0)
            {
                const auto previous = m_previous.find(counters.name);
                if (previous != m_previous.end())
                {
                    const auto& old = previous->second;
                    if (counters.sectorsRead < old.sectorsRead || counters.sectorsWritten < old.sectorsWritten || counters.readsCompleted < old.readsCompleted || counters.writesCompleted < old.writesCompleted)
                    {
                        device.countersValid = false;
                    }
                    else
                    {
                        device.readRate = static_cast<double>(models::counterDelta(old.sectorsRead, counters.sectorsRead)) * kSectorBytes / elapsed;
                        device.writeRate = static_cast<double>(models::counterDelta(old.sectorsWritten, counters.sectorsWritten)) * kSectorBytes / elapsed;
                        device.readIops = models::counterRate(old.readsCompleted, counters.readsCompleted, elapsed);
                        device.writeIops = models::counterRate(old.writesCompleted, counters.writesCompleted, elapsed);
                        if (counters.ioTicksMs >= old.ioTicksMs)
                        {
                            device.busyAvailable = true;
                            device.busyPercent = std::clamp(static_cast<double>(counters.ioTicksMs - old.ioTicksMs) / (elapsed * 1000.0) * 100.0, 0.0, 100.0);
                        }
                    }
                }
            }
            snapshot.devices.push_back(std::move(device));
        }

        m_previous = std::move(currentMap);
        m_lastSample = now;
        m_hasPrevious = true;
        snapshot.elapsedSeconds = elapsed > 0.0 ? elapsed : 0.0;
        snapshot.available = true;
        std::sort(snapshot.devices.begin(), snapshot.devices.end(), [](const models::DiskDevice& a, const models::DiskDevice& b) { return a.name < b.name; });
        return snapshot;
    }
}
