// command line, configuration, sampler, sensors, system information and autostart
#include "app/cli.hpp"
#include "app/config.hpp"
#include "app/sampler.hpp"
#include "app/state.hpp"
#include "platform/autostart.hpp"
#include "sensors/sensor_monitor.hpp"
#include "sysinfo/id_database.hpp"
#include "sysinfo/system.hpp"
#include "temp_dir.hpp"
#include "utils/fs.hpp"
#include <gtest/gtest.h>
#include <atomic>
#include <cstdlib>
#include <thread>

using namespace computer_center;

namespace
{
    // a fake /sys with one CPU chip, two identical drives and a mirrored thermal zone
    void writeSensors(const TempDir& root, const std::string& first, const std::string& second)
    {
        root.write("devices/cpu/hwmon/" + first + "/name", "k10temp\n");
        root.write("devices/cpu/hwmon/" + first + "/temp1_input", "45500\n");
        root.write("devices/cpu/hwmon/" + first + "/temp1_label", "Tctl\n");
        root.write("devices/thermal/hwmon/" + second + "/name", "acpitz\n");
        root.write("devices/thermal/hwmon/" + second + "/temp1_input", "50000\n");
        std::filesystem::create_directories(root / "class/hwmon");
        std::filesystem::create_directory_symlink(root / ("devices/cpu/hwmon/" + first), root / ("class/hwmon/" + first));
        std::filesystem::create_directory_symlink(root / ("devices/thermal/hwmon/" + second), root / ("class/hwmon/" + second));
        std::filesystem::create_directory_symlink(root / "devices/cpu", root / ("devices/cpu/hwmon/" + first + "/device"));
        std::filesystem::create_directory_symlink(root / "devices/thermal", root / ("devices/thermal/hwmon/" + second + "/device"));
    }
}

TEST(Config, RoundTripWithAwkwardNames)
{
    AppConfig config;
    config.refreshIntervalMs = 2000;
    config.warningTempC = 82.5;
    config.closeToTray = false;
    config.loggingEnabled = true;
    config.loggingIntervalSeconds = 60;
    config.scanPath = "/data/\"odd\" \\ #name";
    config.hiddenPages = {"cpu", "system"};
    SensorConfig sensor;
    sensor.visible = false;
    sensor.displayName = "P\xC5\x99\xC3\xADli\xC5\xA1 \"\\n\" # = [x]";
    sensor.warningThreshold = 77.0;
    config.sensors["hwmon:k10temp:pci0000:00/x:temp1"] = sensor;

    const AppConfig loaded = Config::parse(Config::serialize(config));
    EXPECT_EQ(loaded.refreshIntervalMs, 2000);
    EXPECT_EQ(loaded.historyMinutes, 0);
    EXPECT_DOUBLE_EQ(loaded.warningTempC, 82.5);
    EXPECT_FALSE(loaded.closeToTray);
    EXPECT_TRUE(loaded.loggingEnabled);
    EXPECT_EQ(loaded.loggingIntervalSeconds, 60);
    EXPECT_EQ(loaded.scanPath, config.scanPath);
    EXPECT_EQ(loaded.hiddenPages, config.hiddenPages);
    ASSERT_EQ(loaded.sensors.size(), 1U);
    EXPECT_EQ(loaded.sensors.begin()->second, sensor);
    // and the second generation is identical, so escaping does not pile up
    EXPECT_EQ(Config::serialize(loaded), Config::serialize(config));
}

TEST(Config, BadValuesFallBack)
{
    const AppConfig config = Config::parse("[app]\nrefresh_interval_ms = abc\nhistory_minutes = 17\nwarning_temp_c = nan\nshow_tray = maybe\nhidden_pages = \"dashboard, cpu\"\nsensor_interval_ms = 1\nnonsense\n[unknown]\nrefresh_interval_ms = 5000\n");
    EXPECT_EQ(config.refreshIntervalMs, 1000);
    EXPECT_EQ(config.historyMinutes, 0); // written by older versions, ignored
    EXPECT_DOUBLE_EQ(config.warningTempC, 90.0);
    EXPECT_TRUE(config.showTray);
    EXPECT_EQ(config.sensorIntervalMs, 250);
    EXPECT_EQ(config.hiddenPages, std::set<std::string>{"cpu"});
}

TEST(Cli, ParsesOptions)
{
    const auto options = parseCli({"--minimized", "--page", "cpu", "--size", "1000x700", "--delay", "10"});
    EXPECT_TRUE(options.error.empty());
    EXPECT_TRUE(options.minimized);
    EXPECT_EQ(options.page, "cpu");
    EXPECT_EQ(options.width, 1000);
    EXPECT_EQ(options.delayMs, 10);
    EXPECT_FALSE(parseCli({"--page"}).error.empty());
    EXPECT_FALSE(parseCli({"--size", "12"}).error.empty());
    EXPECT_FALSE(parseCli({"--bogus"}).error.empty());
}

TEST(Sensors, RenameSurvivesRestartAndRenumbering)
{
    std::map<std::string, SensorConfig> saved;
    {
        const TempDir root;
        writeSensors(root, "hwmon2", "hwmon0");
        SensorManager manager;
        manager.addSource([&root] { return discoverSysfsSensors(root.str()); });
        ASSERT_EQ(manager.discover(), 2U);
        manager.all().front()->setDisplayName("M\xC5\xAFj procesor");
        saved = Config::parse(Config::serialize([&manager]
        {
            AppConfig config;
            config.sensors = manager.collectConfigs();
            return config;
        }())).sensors;
    }
    // after a reboot the kernel hands out other hwmon numbers
    const TempDir root;
    writeSensors(root, "hwmon0", "hwmon5");
    SensorManager manager;
    manager.setConfigs(saved);
    manager.addSource([&root] { return discoverSysfsSensors(root.str()); });
    manager.discover();
    int renamed = 0;
    for (const auto& sensor : manager.all())
    {
        renamed += sensor->displayName() == "M\xC5\xAFj procesor" ? 1 : 0;
        EXPECT_EQ(sensor->id().find("hwmon0"), std::string::npos) << sensor->id();
    }
    EXPECT_EQ(renamed, 1);
}

TEST(Sensors, RefreshWhilePollingAddsNothing)
{
    const TempDir root;
    writeSensors(root, "hwmon0", "hwmon1");
    SensorManager manager;
    manager.addSource([&root] { return discoverSysfsSensors(root.str()); });
    HistoryStore history;
    AlarmManager alarms;
    std::atomic<int> updates{0};
    SensorMonitor monitor(manager, history, alarms, [&updates] { ++updates; });
    monitor.setIntervalMs(5);
    monitor.start();
    std::thread other([&manager]
    {
        for (int i = 0; i < 50; ++i)
        {
            manager.discover();
        }
    });
    for (int i = 0; i < 50; ++i)
    {
        monitor.requestRediscovery();
        manager.poll();
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    other.join();
    monitor.stop();
    EXPECT_EQ(manager.all().size(), 2U);
    EXPECT_GT(updates.load(), 0);
    EXPECT_FALSE(history.samples(SensorMonitor::historyKey(manager.all().front()->id()), 0).empty());
}

TEST(Sampler, PublishesAndPauses)
{
    AppState state;
    std::atomic<int> updates{0};
    Sampler sampler(state, [&updates] { ++updates; });
    SamplerConfig config;
    config.intervalMs = 50;
    sampler.configure(config);
    sampler.start();
    for (int i = 0; i < 100 && updates < 4; ++i)
    {
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }
    EXPECT_GE(updates.load(), 4);
    const auto snapshot = state.system.latest();
    EXPECT_TRUE(snapshot->cpu->available);
    EXPECT_TRUE(snapshot->memory->available);
    EXPECT_FALSE(snapshot->processes->processes.empty());
    EXPECT_FALSE(state.history.samples("cpu.total", 0).empty());
    config.paused = true;
    sampler.configure(config);
    std::this_thread::sleep_for(std::chrono::milliseconds(300));
    const int before = updates;
    std::this_thread::sleep_for(std::chrono::milliseconds(300));
    EXPECT_EQ(updates.load(), before);
}

TEST(Autostart, HandlesSpacesInThePath)
{
    const TempDir root;
    ::setenv("XDG_CONFIG_HOME", root.str().c_str(), 1);
    EXPECT_FALSE(Autostart::isEnabled());
    ASSERT_TRUE(Autostart::enable("/opt/my apps/100%/computer-center"));
    EXPECT_TRUE(Autostart::isEnabled());
    const auto content = utils::readFile(Autostart::desktopFilePath()).value_or("");
    EXPECT_NE(content.find("Exec=\"/opt/my apps/100%%/computer-center\" --minimized"), std::string::npos) << content;
    EXPECT_TRUE(Autostart::disable());
    EXPECT_FALSE(Autostart::isEnabled());
    ::unsetenv("XDG_CONFIG_HOME");
}

TEST(SysInfo, IdDatabase)
{
    sysinfo::IdDatabase names;
    names.want(0x10de, 0x28a0);
    names.want(0x1234, 0x0001);
    names.parse("# comment\n10de  NVIDIA Corporation\n\t28a0  AD107M [GeForce RTX 4060]\n\t\t17aa 0001  Subsystem\n1234  Other\nC 03  Display controller\n\t00  VGA compatible controller\n\t\t00  VGA controller\nHID 01  Mouse\n");
    EXPECT_EQ(names.vendor(0x10de), "NVIDIA Corporation");
    EXPECT_EQ(names.device(0x10de, 0x28a0), "AD107M [GeForce RTX 4060]");
    EXPECT_EQ(names.device(0x1234, 0x0001), "");
    EXPECT_EQ(names.className(0x030000), "VGA compatible controller");
    EXPECT_EQ(names.className(0x038000), "Display controller");
}

TEST(SysInfo, MemoryModules)
{
    const auto modules = sysinfo::parseMemoryModules(utils::readFile(std::string(TEST_DATA_DIR) + "/dmidecode.txt").value_or(""));
    ASSERT_EQ(modules.size(), 2U);
    EXPECT_EQ(modules[0].locator, "DIMM 0");
    EXPECT_EQ(modules[0].size, "16 GB");
    EXPECT_EQ(modules[0].type, "DDR5");
    EXPECT_EQ(modules[0].configuredSpeed, "4800 MT/s");
    EXPECT_FALSE(modules[0].empty());
    EXPECT_TRUE(modules[1].empty());
    EXPECT_TRUE(sysinfo::parseMemoryModules("").empty());
}

TEST(SysInfo, MissingFilesGiveNoValues)
{
    const TempDir root;
    const sysinfo::Roots roots{root.str() + "/sys", root.str() + "/proc", root.str() + "/etc", {}};
    const auto hardware = sysinfo::readHardware(roots);
    EXPECT_TRUE(hardware.cpu.model.empty());
    EXPECT_TRUE(hardware.pci.empty());
    EXPECT_TRUE(hardware.batteries.empty());
    const auto os = sysinfo::readOs(roots);
    EXPECT_TRUE(os.distro.empty());
    EXPECT_FALSE(os.secureBoot.has_value());
    const auto report = sysinfo::buildReport(os, hardware, {}, {}, 0.0);
    EXPECT_NE(report.find("N/A"), std::string::npos);
    EXPECT_EQ(os.hostname.empty() ? std::string::npos : report.find(os.hostname), std::string::npos);
}

TEST(SysInfo, BatteryHealthFromCharge)
{
    const TempDir root;
    const std::string base = "sys/class/power_supply/BAT0/";
    root.write(base + "type", "Battery\n");
    root.write(base + "capacity", "80\n");
    root.write(base + "charge_full", "4000000\n");
    root.write(base + "charge_full_design", "5000000\n");
    root.write(base + "voltage_min_design", "15000000\n");
    root.write(base + "voltage_now", "16000000\n");
    root.write(base + "current_now", "-1000000\n");
    root.write("sys/class/power_supply/AC/type", "Mains\n");
    const auto batteries = sysinfo::readBatteries(sysinfo::Roots{root.str() + "/sys", "", "", {}});
    ASSERT_EQ(batteries.size(), 1U);
    EXPECT_NEAR(batteries[0].healthPercent.value_or(0), 80.0, 0.01);
    EXPECT_NEAR(batteries[0].energyDesignWh.value_or(0), 75.0, 0.01);
    EXPECT_NEAR(batteries[0].powerW.value_or(0), 16.0, 0.01);
    EXPECT_FALSE(batteries[0].cycles.has_value());
}

TEST(Sensors, FansAreFoundWithoutLimits)
{
    const TempDir root;
    writeSensors(root, "hwmon0", "hwmon1");
    root.write("devices/fan/hwmon/hwmon2/name", "acpi_fan\n");
    root.write("devices/fan/hwmon/hwmon2/fan1_input", "2200\n");
    root.write("devices/fan/hwmon/hwmon2/fan2_input", "65535\n");
    std::filesystem::create_directory_symlink(root / "devices/fan/hwmon/hwmon2", root / "class/hwmon/hwmon2");
    SensorManager manager;
    manager.addSource([&root] { return discoverSysfsSensors(root.str()); });
    ASSERT_EQ(manager.discover(), 4U);
    manager.setDefaultThresholds(50.0, 60.0);
    manager.poll();
    const auto all = manager.all();
    const auto& fan = all[2]; // behind the temperatures
    EXPECT_TRUE(fan->isFan());
    EXPECT_EQ(fan->name(), "Fan");
    EXPECT_DOUBLE_EQ(fan->current(), 2200.0);
    EXPECT_EQ(fan->status(), SensorStatus::Normal); // 2200 is no temperature
    EXPECT_FALSE(all[3]->available()); // nonsense of an unconnected input
}
