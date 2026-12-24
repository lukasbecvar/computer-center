// disk scanner, block devices, SMART, file types and the privileged helper
#include "platform/process.hpp"
#include "storage/block_devices.hpp"
#include "storage/file_types.hpp"
#include "storage/scanner.hpp"
#include "storage/smart.hpp"
#include "temp_dir.hpp"
#include "utils/fs.hpp"
#include <gtest/gtest.h>
#include <chrono>
#include <cstdlib>
#include <thread>
#include <sys/stat.h>

using namespace computer_center;
using namespace computer_center::storage;

namespace
{
    SmartReport loadReport(const std::string& name, int exitCode = 0)
    {
        return parseSmartJson(utils::readFile(std::string(TEST_DATA_DIR) + "/" + name).value_or(""), exitCode);
    }

    std::uint64_t duBytes(const std::string& path)
    {
        // du counts 1024 byte blocks here
        const auto result = runProcess({"du", "-xsk", path});
        return std::strtoull(result.output.c_str(), nullptr, 10) * 1024U;
    }
}

TEST(FileTypes, Extensions)
{
    EXPECT_EQ(fileExtension("photo.JPG"), "jpg");
    EXPECT_EQ(fileExtension("archive.tar.gz"), "gz");
    EXPECT_EQ(fileExtension(".bashrc"), "");
    EXPECT_EQ(fileExtension("README"), "");
    EXPECT_EQ(fileExtension("trailing."), "");
    EXPECT_EQ(fileExtension("libfoo.so.1.2.3"), "so");
    EXPECT_EQ(fileExtension("log.1"), "");
    EXPECT_EQ(fileExtension("a.b c"), "");
    EXPECT_EQ(fileExtension("x.averyveryverylongone"), "");
    EXPECT_EQ(categoryForExtension("mkv"), FileCategory::Video);
    EXPECT_EQ(categoryForExtension("cpp"), FileCategory::Code);
    EXPECT_EQ(categoryForExtension("whatever"), FileCategory::Other);
}

TEST(Scanner, MatchesDuWithLinks)
{
    const TempDir dir;
    dir.write("a/big.mkv", std::string(300000, 'x'));
    dir.write("a/deep/er/small.txt", "hello");
    dir.write("b/data.bin", std::string(50000, 'y'));
    std::filesystem::create_hard_link(dir / "b/data.bin", dir / "a/same.bin");
    std::filesystem::create_directory_symlink("/usr", dir / "b/usr");
    std::filesystem::create_symlink(dir / "a", dir / "loop");
    std::filesystem::create_directory(dir / "empty");
    dir.write("P\xC5\x99\xC3\xADli\xC5\xA1/k\xC5\xAF\xC5\x88.txt", "x");

    Scanner scanner;
    const auto result = scanner.scan(dir.str());
    ASSERT_TRUE(result.error.empty()) << result.error;
    EXPECT_FALSE(result.cancelled);
    EXPECT_EQ(result.totalBytes(), duBytes(dir.str()));
    EXPECT_EQ(result.hardLinkDuplicates, 1U);
    EXPECT_EQ(result.directories.front().totalFiles, 6U); // four files and two symbolic links
    ASSERT_FALSE(result.largest.empty());
    EXPECT_TRUE(result.largest.front().path.ends_with("/a/big.mkv"));
    EXPECT_EQ(result.largest.front().apparentBytes, 300000U);
    EXPECT_GE(result.categoryBytes[static_cast<std::size_t>(FileCategory::Video)], 300000U);
    EXPECT_EQ(result.categoryFiles[static_cast<std::size_t>(FileCategory::Document)], 2U);
    // children are sorted and paths can be rebuilt
    const auto& children = result.directories.front().children;
    ASSERT_EQ(children.size(), 4U);
    EXPECT_EQ(result.pathOf(children.front()), (dir / "a").string());
    for (std::size_t i = 1; i < children.size(); ++i)
    {
        EXPECT_GE(result.directories[children[i - 1]].totalBytes, result.directories[children[i]].totalBytes);
    }
}

TEST(Scanner, KeepsOnlyTheLargestFiles)
{
    const TempDir dir;
    for (int i = 0; i < 260; ++i)
    {
        dir.write("f" + std::to_string(i), std::string(static_cast<std::size_t>(4096 * (1 + i % 7)), 'x'));
    }
    Scanner scanner;
    const auto result = scanner.scan(dir.str());
    EXPECT_EQ(result.largest.size(), kLargestFilesLimit);
    for (std::size_t i = 1; i < result.largest.size(); ++i)
    {
        EXPECT_GE(result.largest[i - 1].bytes, result.largest[i].bytes);
    }
    EXPECT_EQ(result.directories.front().totalFiles, 260U);
}

TEST(Scanner, CountsInaccessibleFolders)
{
    if (::geteuid() == 0)
    {
        GTEST_SKIP() << "root can read everything";
    }
    const TempDir dir;
    dir.write("secret/file", "x");
    dir.write("open/file", "x");
    ::chmod((dir / "secret").c_str(), 0);
    Scanner scanner;
    const auto result = scanner.scan(dir.str());
    EXPECT_TRUE(result.error.empty());
    EXPECT_EQ(result.inaccessible, 1U);
    EXPECT_EQ(result.directories.front().totalFiles, 1U);
}

TEST(Scanner, ReportsBadRoots)
{
    const TempDir dir;
    dir.write("file", "x");
    Scanner scanner;
    EXPECT_FALSE(scanner.scan(dir.str() + "/missing").error.empty());
    EXPECT_FALSE(scanner.scan(dir.str() + "/file").error.empty());
}

TEST(Scanner, SkipsOtherFileSystems)
{
    Scanner scanner;
    const auto result = scanner.scan("/dev"); // holds shm, pts and mqueue mounts
    EXPECT_GT(result.skippedMounts, 0U);
}

TEST(Scanner, CancelsQuickly)
{
    Scanner scanner;
    scanner.start("/");
    std::this_thread::sleep_for(std::chrono::milliseconds(150));
    if (!scanner.running())
    {
        GTEST_SKIP() << "the file system is too small to cancel in time";
    }
    const auto started = std::chrono::steady_clock::now();
    scanner.cancel();
    while (scanner.running() && std::chrono::steady_clock::now() - started < std::chrono::seconds(5))
    {
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    EXPECT_LT(std::chrono::steady_clock::now() - started, std::chrono::seconds(1));
    ASSERT_NE(scanner.result(), nullptr);
    EXPECT_TRUE(scanner.result()->cancelled);
    EXPECT_GT(scanner.result()->totalBytes(), 0U);
}

TEST(BlockDevices, ParsesMountInfo)
{
    const auto mounts = parseMountInfo(
        "29 1 259:2 / / rw,relatime shared:1 - ext4 /dev/nvme0n1p2 rw,errors=remount-ro\n"
        "40 29 0:35 /@home /home/my\\040disk ro,noatime shared:2 master:1 - btrfs /dev/sda1 rw\n"
        "broken line\n");
    ASSERT_EQ(mounts.size(), 2U);
    EXPECT_EQ(mounts[0].major, 259U);
    EXPECT_EQ(mounts[0].filesystem, "ext4");
    EXPECT_FALSE(mounts[0].readOnly);
    EXPECT_EQ(mounts[1].mountpoint, "/home/my disk");
    EXPECT_EQ(mounts[1].source, "/dev/sda1");
    EXPECT_TRUE(mounts[1].readOnly);
}

TEST(BlockDevices, ListsDisksPartitionsAndEncryptedVolumes)
{
    const TempDir root;
    root.write("sys/block/sda/size", "2000\n");
    root.write("sys/block/sda/device/model", "Example Disk\n");
    root.write("sys/block/sda/queue/rotational", "1\n");
    root.write("sys/block/loop0/size", "10\n");
    root.write("sys/block/loop0/device/model", "no\n");
    root.write("sys/block/sr0/size", "0\n");
    root.write("sys/block/sr0/device/model", "Empty\n");
    root.write("sys/class/block/sda/size", "2000\n");
    root.write("sys/class/block/sda/dev", "8:0\n");
    for (const char* name : {"sda1", "sda10", "sda2"})
    {
        root.write(std::string("sys/class/block/sda/") + name + "/partition", "1\n");
        root.write(std::string("sys/class/block/") + name + "/size", "500\n");
    }
    root.write("sys/class/block/sda1/dev", "8:1\n");
    root.write("sys/class/block/sda2/dev", "8:2\n");
    root.write("sys/class/block/sda10/dev", "8:10\n");
    std::filesystem::create_directories(root / "sys/class/block/sda2/holders/dm-0");
    root.write("sys/class/block/dm-0/size", "490\n");
    root.write("sys/class/block/dm-0/dev", "252:0\n");
    root.write("sys/class/block/dm-0/dm/name", "secret\n");
    root.write("udev/b8:2", "S:disk/by-uuid/x\nE:ID_FS_TYPE=crypto_LUKS\n");
    root.write("mountinfo", "1 0 252:0 / / rw - ext4 /dev/mapper/secret rw\n2 1 0:50 /@ " + root.str() + " rw - btrfs /dev/sda1 rw\n");

    const auto disks = listDisks(root.str() + "/sys", root.str() + "/mountinfo", root.str() + "/udev");
    ASSERT_EQ(disks.size(), 1U);
    EXPECT_EQ(disks[0].model, "Example Disk");
    EXPECT_EQ(disks[0].sizeBytes, 2000U * 512U);
    EXPECT_TRUE(disks[0].rotational);
    const auto& volumes = disks[0].volumes;
    ASSERT_EQ(volumes.size(), 4U);
    EXPECT_EQ(volumes[0].name, "sda1");
    EXPECT_EQ(volumes[0].filesystem, "btrfs");
    ASSERT_EQ(volumes[0].mountpoints.size(), 1U);
    EXPECT_GT(volumes[0].totalBytes, 0U);
    EXPECT_EQ(volumes[1].name, "sda2");
    EXPECT_EQ(volumes[1].filesystem, "crypto_LUKS");
    EXPECT_EQ(volumes[2].name, "dm-0");
    EXPECT_EQ(volumes[2].depth, 1);
    EXPECT_EQ(volumes[2].label, "secret");
    EXPECT_EQ(volumes[2].mountpoints.front(), "/");
    EXPECT_EQ(volumes[3].name, "sda10");
}

TEST(Smart, HealthyNvme)
{
    const auto report = loadReport("smart_nvme.json");
    ASSERT_EQ(report.status, SmartStatus::Ok);
    EXPECT_TRUE(report.passed.value_or(false));
    EXPECT_DOUBLE_EQ(report.temperatureC.value_or(0), 44.0);
    EXPECT_DOUBLE_EQ(report.wearPercent.value_or(0), 3.0);
    EXPECT_EQ(report.powerOnHours, 1234U);
    EXPECT_EQ(report.bytesWritten, 512000000000U);
    EXPECT_EQ(report.errors, 0U);
    EXPECT_TRUE(report.warnings.empty());
    for (const auto& attribute : report.attributes)
    {
        EXPECT_EQ(attribute.state, AttributeState::Good) << attribute.name;
    }
}

TEST(Smart, FindingsAreNotErrors)
{
    const auto report = loadReport("smart_sata.json", 64);
    ASSERT_EQ(report.status, SmartStatus::Ok);
    ASSERT_EQ(report.warnings.size(), 1U);
    EXPECT_EQ(report.attributes.size(), 6U);
    EXPECT_EQ(report.attributes[0].state, AttributeState::Warning); // eight reallocated sectors
    EXPECT_EQ(report.attributes[1].state, AttributeState::Good);
    EXPECT_EQ(report.attributes[3].state, AttributeState::Warning); // failed in the past
    EXPECT_EQ(report.errors, 8U);
    EXPECT_DOUBLE_EQ(report.wearPercent.value_or(0), 12.0);
    EXPECT_EQ(report.bytesWritten, 1073741824U);
}

TEST(Smart, FailingDrive)
{
    const auto report = loadReport("smart_failing.json", 24);
    ASSERT_EQ(report.status, SmartStatus::Ok);
    EXPECT_FALSE(report.passed.value_or(true));
    EXPECT_EQ(report.warnings.size(), 2U);
    EXPECT_EQ(report.attributes[0].state, AttributeState::Failed);
}

TEST(Smart, StandbyUnsupportedAndGarbage)
{
    EXPECT_EQ(loadReport("smart_standby.json", 2).status, SmartStatus::Standby);
    const auto unsupported = loadReport("smart_unsupported.json", 1);
    EXPECT_EQ(unsupported.status, SmartStatus::Unsupported);
    EXPECT_NE(unsupported.message.find("USB bridge"), std::string::npos);
    EXPECT_EQ(parseSmartJson("", 1).status, SmartStatus::Error);
    EXPECT_EQ(parseSmartJson("[1,2]", 0).status, SmartStatus::Error);
    EXPECT_EQ(parseSmartJson(R"({"helper_error":"Not a physical disk"})", 64).message, "Not a physical disk");
    // values of unexpected types must not throw
    EXPECT_NO_THROW((void)parseSmartJson(R"({"smartctl":{"messages":7,"exit_status":"x"},"smart_status":{"passed":"yes"},"temperature":[1],"ata_smart_attributes":{"table":[1,{"id":"a","raw":{"value":-5}}]}})", 0));
}

TEST(Process, OutputExitCodeAndCancel)
{
    const auto result = runProcess({"sh", "-c", "echo out; echo err >&2; exit 7"});
    EXPECT_TRUE(result.started);
    EXPECT_EQ(result.output, "out\n");
    EXPECT_EQ(result.error, "err\n");
    EXPECT_EQ(result.exitCode, 7);
    EXPECT_FALSE(runProcess({"/no/such/program"}).started);
    const std::atomic<bool> cancel{true};
    const auto started = std::chrono::steady_clock::now();
    EXPECT_TRUE(runProcess({"sleep", "20"}, &cancel).cancelled);
    EXPECT_LT(std::chrono::steady_clock::now() - started, std::chrono::seconds(3));
}

TEST(Helper, RefusesEverythingButPhysicalDisks)
{
    for (const std::vector<std::string>& arguments : std::vector<std::vector<std::string>>{
             {"smart", "../sda"}, {"smart", "/dev/sda"}, {"smart", "-a"}, {"smart", ""}, {"smart", "loop0"}, {"smart", "sda;id"}, {"smart", "nosuchdisk"}, {"smart", "nvme0n1.."}})
    {
        std::vector<std::string> command{HELPER_PATH};
        command.insert(command.end(), arguments.begin(), arguments.end());
        const auto result = runProcess(command);
        EXPECT_EQ(result.exitCode, 64) << arguments[1];
        EXPECT_NE(result.output.find("Not a physical disk"), std::string::npos) << arguments[1];
    }
    EXPECT_EQ(runProcess({HELPER_PATH}).exitCode, 64);
    EXPECT_EQ(runProcess({HELPER_PATH, "shell"}).exitCode, 64);
    EXPECT_EQ(runProcess({HELPER_PATH, "smart", "sda", "extra"}).exitCode, 64);
}
