// logs for later analysis
#include "recording/recorder.hpp"
#include "temp_dir.hpp"
#include "utils/fs.hpp"
#include <gtest/gtest.h>
#include <thread>

using namespace computer_center;

namespace
{
    std::vector<std::string> lines(const std::string& path)
    {
        std::ifstream file(path);
        std::vector<std::string> result;
        for (std::string line; std::getline(file, line);)
        {
            result.push_back(line);
        }
        return result;
    }

    std::string afterTime(const std::string& row)
    {
        return row.substr(row.find(','));
    }
}

TEST(Recording, WritesRowsAndAddsColumnsLater)
{
    const TempDir dir;
    RecordingFile file;
    std::string error;
    const auto now = std::chrono::system_clock::now();
    ASSERT_TRUE(file.open(dir.str() + "/logs", now, error)) << error;
    ASSERT_TRUE(file.append(now, {{"a", "CPU, main", "\xC2\xB0\x43", 1, 61.25}, {"b", "Battery", "V", 3, 16.619}}, error)) << error;
    ASSERT_TRUE(file.append(now + std::chrono::seconds(65), {{"b", "Battery", "V", 3, std::nullopt}, {"c", "Battery", "V", 3, 3.794}}, error)) << error;
    ASSERT_TRUE(file.append(now + std::chrono::seconds(70), {{"a", "Renamed", "\xC2\xB0\x43", 1, 60.0}}, error)) << error;
    const auto text = lines(file.path());
    ASSERT_EQ(text.size(), 4U);
    EXPECT_EQ(text[0], "Time,\"CPU, main [\xC2\xB0\x43]\",Battery [V],Battery (2) [V]");
    EXPECT_EQ(afterTime(text[1]).substr(0, 4), ",61.");
    EXPECT_TRUE(text[1].ends_with(",16.619,"));
    EXPECT_EQ(afterTime(text[2]), ",,,3.794");
    EXPECT_EQ(afterTime(text[3]), ",60.0,,");
    EXPECT_EQ(file.bytes(), std::filesystem::file_size(file.path()));

    const auto list = listRecordings(dir.str() + "/logs");
    ASSERT_EQ(list.size(), 1U);
    EXPECT_EQ(list[0].seconds, 70.0);
    EXPECT_EQ(list[0].started, text[1].substr(0, 19));
}

TEST(Recording, ExportsAndDeletesOnlyLogs)
{
    const TempDir dir;
    RecordingFile file;
    std::string error;
    const auto now = std::chrono::system_clock::now();
    ASSERT_TRUE(file.open(dir.str(), now, error));
    ASSERT_TRUE(file.append(now, {{"a", "A", "", 0, 1.0}}, error));
    const std::string first = file.path();
    ASSERT_TRUE(file.open(dir.str(), now, error)); // the same second
    EXPECT_NE(file.path(), first);
    EXPECT_FALSE(exportRecording(first, first, error));
    EXPECT_TRUE(exportRecording(first, dir.str() + "/copy.csv", error)) << error;
    EXPECT_EQ(utils::readFile(first), utils::readFile(dir.str() + "/copy.csv"));
    EXPECT_FALSE(exportRecording(first, dir.str() + "/missing/copy.csv", error));
    EXPECT_FALSE(removeRecording(dir.str() + "/copy.csv", error));
    EXPECT_TRUE(removeRecording(first, error)) << error;
    EXPECT_FALSE(std::filesystem::exists(first));
    EXPECT_TRUE(listRecordings(dir.str() + "/nowhere").empty());
}

TEST(Recording, FindsVoltageCurrentPowerAndCharge)
{
    const TempDir root;
    root.write("class/hwmon/hwmon0/name", "BAT1\n");
    root.write("class/hwmon/hwmon0/in0_input", "16619\n");
    root.write("class/hwmon/hwmon0/power1_input", "12500000\n");
    root.write("class/hwmon/hwmon0/device/capacity", "99\n");
    root.write("class/hwmon/hwmon1/name", "nct6775\n");
    root.write("class/hwmon/hwmon1/in3_input", "3344\n");
    root.write("class/hwmon/hwmon1/in4_input", "1200\n");
    root.write("class/hwmon/hwmon1/in4_label", "Vcore\n");
    root.write("class/hwmon/hwmon1/in4_max", "1500\n");
    root.write("class/hwmon/hwmon1/intrusion0_alarm", "0\n");
    root.write("class/hwmon/hwmon2/name", "amdgpu\n");
    root.write("class/hwmon/hwmon2/power1_average", "33000000\n");
    root.write("class/hwmon/hwmon3/name", "nct6775\n");
    root.write("class/hwmon/hwmon3/in3_input", "oops\n");
    std::map<std::string, std::pair<std::string, std::optional<double>>> found;
    const auto inputs = discoverElectricalInputs(root.str());
    for (const auto& input : inputs)
    {
        found[input.id] = {input.unit, input.read()};
    }
    ASSERT_EQ(found.size(), 7U);
    ASSERT_EQ(inputs.size(), 7U);
    EXPECT_DOUBLE_EQ(found.at("Battery BAT1 voltage").second.value(), 16.619);
    EXPECT_DOUBLE_EQ(found.at("Battery BAT1 power").second.value(), 12.5);
    EXPECT_EQ(found.at("Battery BAT1 charge").first, "%");
    EXPECT_DOUBLE_EQ(found.at("nct6775 voltage 3").second.value(), 3.344);
    EXPECT_DOUBLE_EQ(found.at("nct6775 Vcore voltage").second.value(), 1.2);
    EXPECT_DOUBLE_EQ(found.at("GPU power").second.value(), 33.0);
    EXPECT_FALSE(found.at("nct6775 voltage 3 (2)").second.has_value());
}

TEST(Recording, RecorderWritesUntilItIsSwitchedOff)
{
    const TempDir dir;
    SystemState state;
    auto snapshot = std::make_shared<SystemSnapshot>(*state.latest());
    snapshot->sequence = 1;
    state.publish(snapshot);
    SensorManager sensors;
    sensors.addSource([]
    {
        DiscoveredSensor sensor;
        sensor.id = "cpu";
        sensor.name = "CPU";
        sensor.category = SensorCategory::CPU;
        sensor.read = [] { return 55.5; };
        return std::vector<DiscoveredSensor>{sensor};
    });
    sensors.discover();
    sensors.poll();
    Recorder recorder(state, sensors, [] {});
    recorder.start(dir.str() + "/recordings");
    recorder.configure(true, 1, false);
    for (int i = 0; i < 300 && recorder.status().rows < 2; ++i)
    {
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    const auto status = recorder.status();
    EXPECT_TRUE(status.recording);
    EXPECT_GE(status.rows, 2U);
    recorder.configure(true, 1, true); // paused
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
    const auto paused = recorder.status().rows;
    std::this_thread::sleep_for(std::chrono::milliseconds(1200));
    EXPECT_EQ(recorder.status().rows, paused);
    recorder.configure(false, 1, false);
    EXPECT_FALSE(recorder.status().recording);
    recorder.stop();
    const auto text = lines(status.path);
    ASSERT_GE(text.size(), 3U);
    EXPECT_NE(text[0].find("CPU [\xC2\xB0\x43]"), std::string::npos);
    EXPECT_NE(text[1].find(",55.5,"), std::string::npos);
}

TEST(Recording, ReportsWhyItStopped)
{
    const TempDir dir;
    dir.write("blocked", "a file, not a folder");
    SystemState state;
    auto snapshot = std::make_shared<SystemSnapshot>(*state.latest());
    snapshot->sequence = 1;
    state.publish(snapshot);
    SensorManager sensors;
    sensors.addSource([] { return std::vector<DiscoveredSensor>{{"x", "X", SensorCategory::Other, "", {}, {}, [] { return 1.0; }}}; });
    sensors.discover();
    sensors.poll();
    Recorder recorder(state, sensors, [] {});
    recorder.start(dir.str() + "/blocked");
    recorder.configure(true, 1, false);
    for (int i = 0; i < 200 && recorder.status().recording; ++i)
    {
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    EXPECT_FALSE(recorder.status().recording);
    EXPECT_FALSE(recorder.status().error.empty());
}
