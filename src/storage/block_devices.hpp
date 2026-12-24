#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace computer_center::storage
{
    // a partition or a device stacked on it (LUKS, LVM, RAID)
    struct Volume
    {
        std::string name; // nvme0n1p2, dm-0
        std::string label; // mapper name or file system label
        int depth = 0; // nesting below the disk
        std::uint64_t sizeBytes = 0;
        std::string filesystem; // empty when unknown
        std::vector<std::string> mountpoints;
        std::uint64_t usedBytes = 0;
        std::uint64_t availableBytes = 0; // for ordinary users
        std::uint64_t totalBytes = 0; // of the file system, 0 when not mounted
        bool readOnly = false;
    };

    struct Disk
    {
        std::string name; // nvme0n1
        std::string model;
        std::string serial;
        std::string firmware;
        std::string transport; // NVMe, SATA, USB, ...
        std::uint64_t sizeBytes = 0;
        bool rotational = false;
        bool removable = false;
        std::vector<Volume> volumes;
    };

    struct Mount
    {
        std::uint32_t major = 0;
        std::uint32_t minor = 0;
        std::string root;
        std::string mountpoint;
        std::string filesystem;
        std::string source;
        bool readOnly = false;
    };

    [[nodiscard]] std::vector<Mount> parseMountInfo(std::string_view content);
    // physical disks with their volumes; virtual devices (loop, zram) are left out
    [[nodiscard]] std::vector<Disk> listDisks(const std::string& sysRoot = "/sys", const std::string& mountinfoPath = "/proc/self/mountinfo", const std::string& udevRoot = "/run/udev/data");
    [[nodiscard]] std::string filesystemTypeOf(const std::string& path);
    // "SSD", "HDD", "NVMe SSD", ...
    [[nodiscard]] std::string diskKind(const Disk& disk);
}
