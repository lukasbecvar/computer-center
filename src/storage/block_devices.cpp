#include "storage/block_devices.hpp"
#include "models/disk.hpp"
#include "utils/fs.hpp"
#include "utils/parse.hpp"
#include <algorithm>
#include <filesystem>
#include <map>
#include <optional>
#include <set>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <sys/sysmacros.h>

namespace computer_center::storage
{
    namespace fs = std::filesystem;

    namespace
    {
        std::string unescapeOctal(std::string_view text)
        {
            const auto octal = [](char c) { return c >= '0' && c <= '7'; };
            std::string result;
            for (std::size_t i = 0; i < text.size(); ++i)
            {
                if (text[i] == '\\' && i + 3 < text.size() && octal(text[i + 1]) && octal(text[i + 2]) && octal(text[i + 3]))
                {
                    result.push_back(static_cast<char>((text[i + 1] - '0') * 64 + (text[i + 2] - '0') * 8 + (text[i + 3] - '0')));
                    i += 3;
                }
                else
                {
                    result.push_back(text[i]);
                }
            }
            return result;
        }

        std::string readText(const fs::path& path)
        {
            return utils::readTrimmedFile(path.string()).value_or("");
        }

        std::vector<std::string> entryNames(const fs::path& directory)
        {
            std::vector<std::string> names;
            std::error_code error;
            for (fs::directory_iterator it(directory, error), end; !error && it != end; it.increment(error))
            {
                names.push_back(it->path().filename().string());
            }
            // sda2 before sda10
            std::sort(names.begin(), names.end(), [](const std::string& a, const std::string& b) { return a.size() != b.size() ? a.size() < b.size() : a < b; });
            return names;
        }

        std::string detectTransport(const std::string& name, const std::string& devicePath)
        {
            if (name.starts_with("nvme"))
            {
                return "NVMe";
            }
            if (name.starts_with("mmcblk"))
            {
                return "SD / eMMC";
            }
            if (devicePath.find("/usb") != std::string::npos)
            {
                return "USB";
            }
            if (devicePath.find("/ata") != std::string::npos)
            {
                return "SATA";
            }
            if (devicePath.find("/virtio") != std::string::npos)
            {
                return "VirtIO";
            }
            return name.starts_with("sd") ? "SCSI" : "";
        }

        class DiskLister
        {
            public:
                DiskLister(const std::string& sysRoot, std::vector<Mount> mounts, std::string udevRoot): m_block(sysRoot + "/class/block"), m_mounts(std::move(mounts)), m_udevRoot(std::move(udevRoot)) {}

                void addVolumes(Disk& disk, const std::string& name, int depth)
                {
                    if (depth > 8 || !m_visited.insert(name).second)
                    {
                        return;
                    }
                    const fs::path path = m_block / name;
                    Volume volume = describe(name, depth);
                    const bool wholeDisk = name == disk.name;
                    // an unpartitioned disk with a file system is its own volume
                    if (!wholeDisk || !volume.mountpoints.empty() || !volume.filesystem.empty())
                    {
                        disk.volumes.push_back(std::move(volume));
                    }
                    const int next = wholeDisk ? depth : depth + 1;
                    if (wholeDisk)
                    {
                        for (const auto& entry : entryNames(path))
                        {
                            if (utils::pathExists((path / entry / "partition").string()))
                            {
                                addVolumes(disk, entry, next);
                            }
                        }
                    }
                    for (const auto& holder : entryNames(path / "holders"))
                    {
                        addVolumes(disk, holder, next);
                    }
                }

            private:
                Volume describe(const std::string& name, int depth) const
                {
                    const fs::path path = m_block / name;
                    Volume volume;
                    volume.name = name;
                    volume.depth = depth;
                    volume.sizeBytes = utils::readU64File((path / "size").string()).value_or(0) * 512U;
                    volume.label = readText(path / "dm" / "name");
                    const std::string device = readText(path / "dev"); // major:minor
                    readUdev(device, volume);
                    for (const auto& mount : m_mounts)
                    {
                        const bool sameNumber = std::to_string(mount.major) + ":" + std::to_string(mount.minor) == device;
                        if (!sameNumber && !sameSource(mount, name, volume))
                        {
                            continue;
                        }
                        if (std::error_code error; !fs::is_directory(mount.mountpoint, error))
                        {
                            continue; // containers mount single files
                        }
                        volume.filesystem = mount.filesystem;
                        volume.readOnly = mount.readOnly;
                        volume.mountpoints.push_back(mount.mountpoint);
                    }
                    // the shortest mount point is the most useful one to show first
                    std::stable_sort(volume.mountpoints.begin(), volume.mountpoints.end(), [](const std::string& a, const std::string& b) { return a.size() < b.size(); });
                    volume.mountpoints.erase(std::unique(volume.mountpoints.begin(), volume.mountpoints.end()), volume.mountpoints.end());
                    for (const auto& mountpoint : volume.mountpoints)
                    {
                        struct statvfs info {};
                        if (::statvfs(mountpoint.c_str(), &info) == 0 && info.f_blocks > 0)
                        {
                            const std::uint64_t fragment = info.f_frsize > 0 ? info.f_frsize : info.f_bsize;
                            volume.totalBytes = info.f_blocks * fragment;
                            volume.usedBytes = (info.f_blocks - info.f_bfree) * fragment;
                            volume.availableBytes = info.f_bavail * fragment;
                            break;
                        }
                    }
                    return volume;
                }

                // btrfs mounts report an anonymous device number, only the source names the partition
                static bool sameSource(const Mount& mount, const std::string& name, const Volume& volume)
                {
                    if (mount.major != 0 || !mount.source.starts_with("/dev/"))
                    {
                        return false;
                    }
                    if (mount.source == "/dev/" + name || (!volume.label.empty() && mount.source == "/dev/mapper/" + volume.label))
                    {
                        return true;
                    }
                    std::error_code error;
                    const auto resolved = fs::canonical(mount.source, error);
                    return !error && resolved.filename() == name;
                }

                void readUdev(const std::string& device, Volume& volume) const
                {
                    const auto content = utils::readFile(m_udevRoot + "/b" + device, 256U * 1024U);
                    if (!content.has_value())
                    {
                        return;
                    }
                    std::string_view rest = *content;
                    while (!rest.empty())
                    {
                        const auto line = utils::nextLine(rest);
                        if (line.starts_with("E:ID_FS_TYPE="))
                        {
                            volume.filesystem = std::string(line.substr(13));
                        }
                        else if (line.starts_with("E:ID_FS_LABEL=") && volume.label.empty())
                        {
                            volume.label = std::string(line.substr(14));
                        }
                    }
                }

                fs::path m_block;
                std::vector<Mount> m_mounts;
                std::string m_udevRoot;
                std::set<std::string> m_visited;
        };
    }

    std::vector<Mount> parseMountInfo(std::string_view content)
    {
        // 36 35 98:0 /root /mount options [optional fields] - type source super-options
        std::vector<Mount> mounts;
        while (!content.empty())
        {
            const auto fields = utils::splitWhitespace(utils::nextLine(content));
            const auto separator = std::find(fields.begin(), fields.end(), std::string_view("-"));
            if (fields.size() < 9 || separator - fields.begin() < 6 || fields.end() - separator < 3)
            {
                continue;
            }
            const auto colon = fields[2].find(':');
            std::uint64_t major = 0;
            std::uint64_t minor = 0;
            if (colon == std::string_view::npos || !utils::parseU64(fields[2].substr(0, colon), major) || !utils::parseU64(fields[2].substr(colon + 1), minor))
            {
                continue;
            }
            Mount mount;
            mount.major = static_cast<std::uint32_t>(major);
            mount.minor = static_cast<std::uint32_t>(minor);
            mount.root = unescapeOctal(fields[3]);
            mount.mountpoint = unescapeOctal(fields[4]);
            mount.readOnly = fields[5] == "ro" || fields[5].starts_with("ro,");
            mount.filesystem = std::string(separator[1]);
            mount.source = unescapeOctal(separator[2]);
            mounts.push_back(std::move(mount));
        }
        return mounts;
    }

    std::vector<Disk> listDisks(const std::string& sysRoot, const std::string& mountinfoPath, const std::string& udevRoot)
    {
        std::vector<Disk> disks;
        DiskLister lister(sysRoot, parseMountInfo(utils::readFile(mountinfoPath, 4U * 1024U * 1024U).value_or("")), udevRoot);
        const fs::path block(sysRoot + "/block");
        for (const auto& name : entryNames(block))
        {
            const fs::path path = block / name;
            const std::uint64_t sectors = utils::readU64File((path / "size").string()).value_or(0);
            if (models::isVirtualDiskName(name) || sectors == 0 || !utils::pathExists((path / "device").string()))
            {
                continue; // includes empty card readers
            }
            std::error_code error;
            const std::string devicePath = fs::canonical(path, error).string();
            Disk disk;
            disk.name = name;
            disk.sizeBytes = sectors * 512U;
            disk.model = readText(path / "device" / "model");
            if (disk.model.empty())
            {
                disk.model = readText(path / "device" / "name");
            }
            disk.serial = readText(path / "device" / "serial");
            disk.firmware = readText(path / "device" / "firmware_rev");
            if (disk.firmware.empty())
            {
                disk.firmware = readText(path / "device" / "rev");
            }
            disk.transport = detectTransport(name, devicePath);
            disk.rotational = readText(path / "queue" / "rotational") == "1";
            disk.removable = readText(path / "removable") == "1";
            lister.addVolumes(disk, name, 0);
            disks.push_back(std::move(disk));
        }
        return disks;
    }

    std::string filesystemTypeOf(const std::string& path)
    {
        std::error_code error;
        const std::string target = fs::canonical(path, error).string();
        std::string type;
        std::size_t best = 0;
        for (const auto& mount : parseMountInfo(utils::readFile("/proc/self/mountinfo", 4U * 1024U * 1024U).value_or("")))
        {
            const std::string& point = mount.mountpoint;
            const bool inside = point == "/" || target == point || (target.starts_with(point) && target.size() > point.size() && target[point.size()] == '/');
            if (inside && point.size() >= best)
            {
                best = point.size();
                type = mount.filesystem;
            }
        }
        return type;
    }

    std::string diskKind(const Disk& disk)
    {
        const std::string kind = disk.rotational ? "HDD" : "SSD";
        if (disk.transport == "USB")
        {
            return disk.rotational ? "USB drive" : "USB storage";
        }
        if (disk.transport == "SD / eMMC" || disk.transport.empty())
        {
            return disk.transport.empty() ? kind : disk.transport;
        }
        return disk.transport + " " + kind;
    }
}
