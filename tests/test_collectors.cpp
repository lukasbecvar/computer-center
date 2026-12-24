// CPU, memory, disk, network and process collectors and their metrics
#include "collectors/cpu.hpp"
#include "collectors/disk.hpp"
#include "collectors/gpu/gpu_manager.hpp"
#include "collectors/memory.hpp"
#include "collectors/network.hpp"
#include "collectors/processes.hpp"
#include "models/cpu.hpp"
#include "models/disk.hpp"
#include "models/memory.hpp"
#include "models/network.hpp"
#include "models/process.hpp"
#include "utils/format.hpp"
#include <gtest/gtest.h>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <set>
#include <string>
#include <thread>
#include <vector>
#include <unistd.h>

namespace
{
    using computer_center::models::CpuTimes;

    CpuTimes makeTimes(std::uint64_t user, std::uint64_t nice, std::uint64_t system, std::uint64_t idle, std::uint64_t iowait = 0, std::uint64_t irq = 0, std::uint64_t softirq = 0, std::uint64_t steal = 0, std::uint64_t guest = 0,
        std::uint64_t guestNice = 0)
    {
        CpuTimes times;
        times.user = user;
        times.nice = nice;
        times.system = system;
        times.idle = idle;
        times.iowait = iowait;
        times.irq = irq;
        times.softirq = softirq;
        times.steal = steal;
        times.guest = guest;
        times.guestNice = guestNice;
        return times;
    }
}

TEST(CpuMetrics, TotalAndBusyExcludeGuest)
{
    const auto times = makeTimes(10, 2, 3, 40, 5, 1, 1, 1, 100, 50);
    EXPECT_EQ(times.total(), 63U);
    EXPECT_EQ(times.busy(), 23U);
}

TEST(CpuMetrics, UsageBetweenSamples)
{
    const auto previous = makeTimes(100, 0, 0, 100);
    const auto current = makeTimes(200, 0, 0, 200);
    const auto usage = computer_center::models::calculateCpuUsage(previous, current);
    ASSERT_TRUE(usage.valid);
    EXPECT_NEAR(usage.user, 50.0, 1e-9);
    EXPECT_NEAR(usage.idle, 50.0, 1e-9);
    EXPECT_NEAR(usage.total, 50.0, 1e-9);
}

TEST(CpuMetrics, CounterResetIsInvalid)
{
    const auto previous = makeTimes(100, 0, 0, 100);
    const auto current = makeTimes(50, 0, 0, 150);
    const auto usage = computer_center::models::calculateCpuUsage(previous, current);
    EXPECT_FALSE(usage.valid);
    EXPECT_DOUBLE_EQ(usage.total, 0.0);
}

TEST(CpuMetrics, NoDeltaIsInvalid)
{
    const auto times = makeTimes(1, 2, 3, 4);
    const auto usage = computer_center::models::calculateCpuUsage(times, times);
    EXPECT_FALSE(usage.valid);
}

TEST(CpuCollector, ParsesAggregateAndCores)
{
    const std::string content =
        "cpu  100 20 30 400 50 5 6 7 8 9\n"
        "cpu0 50 10 15 200 25 2 3 4 5 6\n"
        "cpu1 50 10 15 200 25 3 3 3 3 3\n"
        "intr 123 4 5\n";
    computer_center::models::CpuTimes aggregate;
    std::vector<computer_center::models::CpuCoreSnapshot> cores;
    ASSERT_TRUE(computer_center::collectors::CpuCollector::parseProcStat(content, aggregate, cores));
    EXPECT_EQ(aggregate.user, 100U);
    EXPECT_EQ(aggregate.guest, 8U);
    EXPECT_EQ(aggregate.guestNice, 9U);
    ASSERT_EQ(cores.size(), 2U);
    EXPECT_EQ(cores[0].index, 0);
    EXPECT_EQ(cores[1].index, 1);
    EXPECT_EQ(cores[1].times.softirq, 3U);
}

TEST(CpuCollector, RejectsMalformedInput)
{
    computer_center::models::CpuTimes aggregate;
    std::vector<computer_center::models::CpuCoreSnapshot> cores;
    EXPECT_FALSE(computer_center::collectors::CpuCollector::parseProcStat("not cpu data", aggregate, cores));
    EXPECT_FALSE(computer_center::collectors::CpuCollector::parseProcStat("cpu  1 2 3\n", aggregate, cores));
}

TEST(MemoryCollector, ParsesMeminfoAndComputesUsage)
{
    const std::string content =
        "MemTotal:       1000 kB\n"
        "MemFree:         100 kB\n"
        "MemAvailable:    400 kB\n"
        "Buffers:          50 kB\n"
        "Cached:          100 kB\n"
        "SReclaimable:     20 kB\n"
        "Active:          300 kB\n"
        "Inactive:        200 kB\n"
        "SwapTotal:       500 kB\n"
        "SwapFree:        200 kB\n";
    const auto snapshot = computer_center::collectors::MemoryCollector::parse(content);
    ASSERT_TRUE(snapshot.available);
    EXPECT_EQ(snapshot.totalKb, 1000U);
    EXPECT_EQ(snapshot.availableKb, 400U);
    EXPECT_EQ(snapshot.usedKb, 600U);
    EXPECT_NEAR(snapshot.usedPercent, 60.0, 1e-9);
    EXPECT_EQ(snapshot.reclaimableKb(), 300U);
    EXPECT_NEAR(snapshot.swapUsedPercent, 60.0, 1e-9);
}

TEST(MemoryCollector, MissingTotalIsUnavailable)
{
    const auto snapshot = computer_center::collectors::MemoryCollector::parse("MemFree: 10 kB\n");
    EXPECT_FALSE(snapshot.available);
    EXPECT_EQ(snapshot.totalKb, 0U);
}

TEST(CounterMath, RatesAndResets)
{
    EXPECT_DOUBLE_EQ(computer_center::models::counterRate(100, 200, 2.0), 50.0);
    EXPECT_DOUBLE_EQ(computer_center::models::counterRate(200, 100, 2.0), 0.0);
    EXPECT_DOUBLE_EQ(computer_center::models::counterRate(100, 200, 0.0), 0.0);
    EXPECT_EQ(computer_center::models::counterDelta(200, 100), 0U);
    EXPECT_EQ(computer_center::models::counterDelta(100, 200), 100U);
}

TEST(ProcessMetrics, CpuPercent)
{
    EXPECT_DOUBLE_EQ(computer_center::models::calculateProcessCpuPercent(100, 200, 1.0, 100), 100.0);
    EXPECT_DOUBLE_EQ(computer_center::models::calculateProcessCpuPercent(100, 100, 1.0, 100), 0.0);
    EXPECT_DOUBLE_EQ(computer_center::models::calculateProcessCpuPercent(200, 100, 1.0, 100), 0.0);
    EXPECT_DOUBLE_EQ(computer_center::models::calculateProcessCpuPercent(100, 200, 0.0, 100), 0.0);
}

TEST(ProcessCollector, ParsesStatWithSpacesInCommand)
{
    const std::string line =
        "1234 (my proc) S 1 2 3 4 5 2097152 7 8 9 10 11 12 13 14 15 16 17 "
        "18 19 20 21";
    computer_center::collectors::ProcessCollector::RawStat stat;
    ASSERT_TRUE(computer_center::collectors::ProcessCollector::parseStat(line, stat));
    EXPECT_EQ(stat.pid, 1234);
    EXPECT_EQ(stat.comm, "my proc");
    EXPECT_EQ(stat.state, 'S');
    EXPECT_EQ(stat.ppid, 1);
    EXPECT_EQ(stat.flags, 2097152U);
    EXPECT_EQ(stat.utime, 11U);
    EXPECT_EQ(stat.stime, 12U);
    EXPECT_EQ(stat.priority, 15);
    EXPECT_EQ(stat.nice, 16);
    EXPECT_EQ(stat.threads, 17);
    EXPECT_EQ(stat.starttime, 19U);
    EXPECT_EQ(stat.vsizeBytes, 20U);
    EXPECT_EQ(stat.rssPages, 21);
}

TEST(ProcessCollector, RejectsMalformedStat)
{
    computer_center::collectors::ProcessCollector::RawStat stat;
    EXPECT_FALSE(computer_center::collectors::ProcessCollector::parseStat("1234 bad", stat));
    EXPECT_FALSE(computer_center::collectors::ProcessCollector::parseStat("1234 (x) S 1 2", stat));
}

TEST(NetworkCollector, ParsesProcNetDev)
{
    const std::string content =
        "Inter-|   Receive                                                |  "
        "Transmit\n"
        " face |bytes    packets errs drop fifo frame compressed multicast|bytes "
        "   packets errs drop fifo colls carrier compressed\n"
        "    lo: 1000 10 1 2 0 0 0 0 500 5 3 4 0 0 0 0\n"
        "  eth0: 2000 20 5 6 0 0 0 0 1500 15 7 8 0 0 0 0\n";
    const auto counters = computer_center::collectors::NetworkCollector::parseProcNetDev(content);
    ASSERT_EQ(counters.size(), 2U);
    EXPECT_EQ(counters[0].name, "lo");
    EXPECT_EQ(counters[0].rxBytes, 1000U);
    EXPECT_EQ(counters[1].name, "eth0");
    EXPECT_EQ(counters[1].txDropped, 8U);
}

TEST(NetworkCollector, IgnoresHeadersAndShortLines)
{
    const std::string content =
        "header\n"
        "face\n"
        "  eth0: 1 2 3\n";
    const auto counters = computer_center::collectors::NetworkCollector::parseProcNetDev(content);
    EXPECT_TRUE(counters.empty());
}

TEST(DiskCollector, ParsesDiskstats)
{
    const std::string content =
        "   8       0 sda 100 2 300 4 200 3 400 5 1 10 20\n"
        "   8       1 sda1 10 0 20 0 5 0 6 0 0 1 2\n"
        " 259       0 nvme0n1 1 2 3 4 5 6 7 8 9 10 11\n";
    const auto devices = computer_center::collectors::DiskCollector::parseDiskStats(content);
    ASSERT_EQ(devices.size(), 3U);
    EXPECT_EQ(devices[0].name, "sda");
    EXPECT_EQ(devices[0].readsCompleted, 100U);
    EXPECT_EQ(devices[0].sectorsWritten, 400U);
    EXPECT_EQ(devices[0].ioTicksMs, 10U);
    EXPECT_EQ(devices[2].name, "nvme0n1");
}

TEST(DiskCollector, FiltersPartitionsAndVirtualDevices)
{
    std::vector<computer_center::models::DiskCounters> all(4);
    all[0].name = "sda";
    all[1].name = "sda1";
    all[2].name = "dm-0";
    all[3].name = "nvme0n1p1";
    computer_center::collectors::DiskCollectorConfig config;
    auto selected = computer_center::collectors::DiskCollector::selectDevices(all, config, {}, {"sda1", "nvme0n1p1"});
    ASSERT_EQ(selected.size(), 1U);
    EXPECT_EQ(selected[0].name, "sda");
    config.showPartitions = true;
    selected = computer_center::collectors::DiskCollector::selectDevices(all, config, {}, {"sda1", "nvme0n1p1"});
    ASSERT_EQ(selected.size(), 3U);
}

TEST(DiskCollector, ParsesMountsAndUnescapesPaths)
{
    const std::string content =
        "/dev/nvme0n1p2 / ext4 rw,relatime 0 0\n"
        "/dev/sda1 /mnt/my\\040disk vfat defaults 0 0\n"
        "tmpfs /run tmpfs rw 0 0\n"
        "broken line\n";
    const auto mounts = computer_center::collectors::DiskCollector::parseMounts(content);
    ASSERT_EQ(mounts.size(), 3U);
    EXPECT_EQ(mounts[0].device, "/dev/nvme0n1p2");
    EXPECT_EQ(mounts[0].mountpoint, "/");
    EXPECT_EQ(mounts[0].fsType, "ext4");
    EXPECT_EQ(mounts[1].mountpoint, "/mnt/my disk");
    EXPECT_EQ(mounts[2].device, "tmpfs");
}

TEST(DiskCollector, LivePartitionsReplaceTheirParentDisk)
{
    computer_center::collectors::DiskCollector collector;
    computer_center::collectors::DiskCollectorConfig config;
    config.showPartitions = true;
    config.showVirtualDevices = false;
    const auto snapshot = collector.collect(config);
    ASSERT_TRUE(snapshot.available);
    std::set<std::string> names;
    for (const auto& device : snapshot.devices)
    {
        names.insert(device.name);
    }
    int partitions = 0;
    for (const auto& device : snapshot.devices)
    {
        if (!device.partition)
        {
            continue;
        }
        ++partitions;
        std::error_code error;
        const auto resolved = std::filesystem::canonical(std::filesystem::path("/sys/class/block") / device.name, error);
        if (error)
        {
            continue;
        }
        const std::string parent = resolved.parent_path().filename().string();
        EXPECT_FALSE(parent.empty());
        EXPECT_FALSE(names.contains(parent)) << device.name << " and its parent " << parent << " must not both be reported";
    }
    if (partitions == 0)
    {
        GTEST_SKIP() << "host has no partitions to verify";
    }
}

TEST(DiskHelpers, NamesAndBytes)
{
    EXPECT_TRUE(computer_center::models::isVirtualDiskName("dm-0"));
    EXPECT_TRUE(computer_center::models::isVirtualDiskName("loop0"));
    EXPECT_FALSE(computer_center::models::isVirtualDiskName("sda"));
    EXPECT_TRUE(computer_center::models::isPartitionName("sda1"));
    EXPECT_TRUE(computer_center::models::isPartitionName("nvme0n1p1"));
    EXPECT_FALSE(computer_center::models::isPartitionName("nvme0n1"));
    computer_center::models::DiskCounters counters;
    counters.sectorsRead = 2;
    counters.sectorsWritten = 3;
    EXPECT_EQ(counters.bytesRead(), 1024U);
    EXPECT_EQ(counters.bytesWritten(), 1536U);
}

TEST(Formatting, UnitsAndTime)
{
    EXPECT_EQ(computer_center::utils::formatBytes(1024), "1.0 KiB");
    EXPECT_EQ(computer_center::utils::formatBytes(10ULL * 1024 * 1024), "10.0 MiB");
    EXPECT_EQ(computer_center::utils::formatCpuTime(100, 100), "00:01");
    EXPECT_EQ(computer_center::utils::formatUptime(3661), "01:01:01");
}

TEST(LiveCollectors, CpuMemoryNetworkDisk)
{
    computer_center::collectors::CpuCollector cpu;
    const auto firstCpu = cpu.collect();
    ASSERT_TRUE(firstCpu.available);
    EXPECT_FALSE(firstCpu.cores.empty());
    EXPECT_GE(firstCpu.logicalCores, 1);
    std::this_thread::sleep_for(std::chrono::milliseconds(20));
    const auto secondCpu = cpu.collect();
    EXPECT_TRUE(secondCpu.available);
    EXPECT_TRUE(secondCpu.usage.valid);
    if (secondCpu.temperatureAvailable)
    {
        EXPECT_GT(secondCpu.temperatureC, 0.0);
        EXPECT_LT(secondCpu.temperatureC, 200.0);
    }
    const auto memory = computer_center::collectors::MemoryCollector{}.collect();
    ASSERT_TRUE(memory.available);
    EXPECT_GT(memory.totalKb, 0U);
    EXPECT_LE(memory.availableKb, memory.totalKb);
    computer_center::collectors::NetworkCollector network;
    computer_center::collectors::NetworkCollectorConfig networkConfig;
    networkConfig.includeLoopback = true;
    networkConfig.includeVirtual = true;
    const auto firstNetwork = network.collect(networkConfig);
    ASSERT_TRUE(firstNetwork.available);
    std::this_thread::sleep_for(std::chrono::milliseconds(20));
    const auto secondNetwork = network.collect(networkConfig);
    EXPECT_TRUE(secondNetwork.available);
    computer_center::collectors::DiskCollector disk;
    computer_center::collectors::DiskCollectorConfig diskConfig;
    diskConfig.showPartitions = false;
    diskConfig.showVirtualDevices = false;
    const auto firstDisk = disk.collect(diskConfig);
    ASSERT_TRUE(firstDisk.available);
    std::this_thread::sleep_for(std::chrono::milliseconds(20));
    const auto secondDisk = disk.collect(diskConfig);
    EXPECT_TRUE(secondDisk.available);
}

TEST(LiveCollectors, ProcessesAndDetails)
{
    computer_center::collectors::ProcessCollector collector;
    computer_center::collectors::ProcessCollectorConfig config;
    config.showThreads = false;
    config.showKernelThreads = true;
    const auto first = collector.collect(config);
    ASSERT_TRUE(first->available);
    EXPECT_FALSE(first->processes.empty());
    bool foundSelf = false;
    for (const auto& process : first->processes)
    {
        if (process.pid == static_cast<std::int32_t>(::getpid()))
        {
            foundSelf = true;
            EXPECT_FALSE(process.command.empty());
            EXPECT_FALSE(process.app.empty());
            EXPECT_EQ(process.user.empty(), false);
            break;
        }
    }
    EXPECT_TRUE(foundSelf);
    std::this_thread::sleep_for(std::chrono::milliseconds(20));
    const auto second = collector.collect(config);
    EXPECT_TRUE(second->available);
    const auto details = computer_center::collectors::ProcessCollector::readDetails(::getpid());
    ASSERT_NE(details, nullptr);
    EXPECT_EQ(details->pid, static_cast<std::int32_t>(::getpid()));
    EXPECT_FALSE(details->command.empty());
    EXPECT_FALSE(details->state.empty());
}

TEST(LiveCollectors, GpuManagerNeverThrows)
{
    computer_center::collectors::gpu::GpuManager manager;
    EXPECT_NO_THROW(manager.initialize());
    EXPECT_TRUE(manager.initialized());
    EXPECT_NO_THROW({
        const auto snapshot = manager.collect(0);
        EXPECT_FALSE(snapshot.providerStatus.empty());
    });
    EXPECT_NO_THROW(manager.shutdown());
}
