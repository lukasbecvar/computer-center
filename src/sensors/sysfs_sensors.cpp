#include "sensors/sensor_source.hpp"
#include "utils/fs.hpp"
#include "utils/logger.hpp"
#include "utils/parse.hpp"
#include <algorithm>
#include <cctype>
#include <filesystem>
#include <map>
#include <set>
#include <string_view>

namespace computer_center
{
    namespace fs = std::filesystem;

    namespace
    {
        std::string lower(std::string text)
        {
            std::transform(text.begin(), text.end(), text.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            return text;
        }

        bool containsAny(const std::string& text, std::initializer_list<std::string_view> needles)
        {
            return std::any_of(needles.begin(), needles.end(), [&text](std::string_view needle) { return text.find(needle) != std::string::npos; });
        }

        std::optional<double> readCelsius(const std::string& path)
        {
            const auto content = utils::readTrimmedFile(path);
            std::int64_t raw = 0;
            if (!content.has_value() || !utils::parseI64(*content, raw))
            {
                return std::nullopt;
            }
            const double value = static_cast<double>(raw) / 1000.0;
            if (value < -60.0 || value > 200.0)
            {
                return std::nullopt;
            }
            return value;
        }

        std::optional<double> readRpm(const std::string& path)
        {
            const auto content = utils::readTrimmedFile(path);
            std::int64_t raw = 0;
            // zero is a standing fan; controllers without a sensor report nonsense above any real speed
            if (!content.has_value() || !utils::parseI64(*content, raw) || raw < 0 || raw > 30000)
            {
                return std::nullopt;
            }
            return static_cast<double>(raw);
        }

        SensorCategory classify(const std::string& chipName, const std::string& labelText, const std::string& devicePath)
        {
            const std::string chip = lower(chipName);
            const std::string label = lower(labelText);
            const std::string device = lower(devicePath);
            if (containsAny(chip, {"amdgpu", "nouveau", "nvidia", "radeon", "i915"}) || chip == "xe" || device.find("/drm/") != std::string::npos)
            {
                return SensorCategory::GPU;
            }
            if (containsAny(chip, {"nvme", "drivetemp"}))
            {
                return SensorCategory::Storage;
            }
            if (containsAny(chip, {"coretemp", "k10temp", "k8temp", "zenpower", "cpu_thermal", "via_cputemp", "x86_pkg_temp", "soc_thermal"}) || containsAny(label, {"package", "tctl", "tdie", "tccd", "cpu"}))
            {
                return SensorCategory::CPU;
            }
            if (containsAny(chip, {"nct", "it8", "w83", "f718", "asus", "gigabyte", "dell", "thinkpad", "acpitz", "pch"}) || containsAny(label, {"pch", "systin", "auxtin", "motherboard"}))
            {
                return SensorCategory::Motherboard;
            }
            return SensorCategory::Other;
        }

        bool matchesNumbered(std::string_view name, std::string_view prefix)
        {
            if (!name.starts_with(prefix) || name.size() == prefix.size())
            {
                return false;
            }
            return std::all_of(name.begin() + static_cast<std::ptrdiff_t>(prefix.size()), name.end(), [](unsigned char c) { return std::isdigit(c) != 0; });
        }

        // physical location without the parts numbered in probe order (hwmon3, nvme0, phy0), they change between boots
        std::string stableLocation(const std::string& devicePath, const std::string& sysRoot)
        {
            std::string result;
            const std::string prefix = sysRoot + "/devices/";
            std::string_view rest = devicePath;
            if (rest.starts_with(prefix))
            {
                rest.remove_prefix(prefix.size());
            }
            while (!rest.empty())
            {
                const auto slash = rest.find('/');
                std::string part(rest.substr(0, slash));
                rest = slash == std::string_view::npos ? std::string_view{} : rest.substr(slash + 1);
                bool unstable = part.empty() || part == "hwmon" || part == "nvme" || part == "ieee80211";
                for (const auto numbered : {"hwmon", "nvme", "phy", "host", "input"})
                {
                    unstable = unstable || matchesNumbered(part, numbered);
                }
                if (unstable || part.starts_with("target") || (part.size() == 7 && std::count(part.begin(), part.end(), ':') == 3))
                {
                    continue; // SCSI addresses contain the host number
                }
                // HID devices end with an instance counter: 0003:046D:C539.0004
                if (const auto dot = part.rfind('.'); dot != std::string::npos && std::count(part.begin(), part.end(), ':') == 2 && part.size() - dot == 5 && part.size() > 14)
                {
                    part.resize(dot);
                }
                result += (result.empty() ? "" : "/") + part;
            }
            return result;
        }

        std::string sanitized(std::string text)
        {
            for (char& c : text)
            {
                if (std::isspace(static_cast<unsigned char>(c)) != 0 || c == '"' || c == '\\')
                {
                    c = '_';
                }
            }
            return text;
        }

        std::string friendlyChipName(const std::string& chip, const std::string& devicePath)
        {
            if (chip == "k10temp" || chip == "coretemp" || chip == "zenpower")
            {
                return "CPU";
            }
            if (chip == "acpitz")
            {
                return "ACPI thermal zone";
            }
            if (chip == "nvme" || chip == "drivetemp")
            {
                return utils::readTrimmedFile(devicePath + "/model").value_or(chip);
            }
            if (const auto phy = chip.find("_phy"); phy != std::string::npos)
            {
                return "Wi-Fi " + chip.substr(0, phy);
            }
            return chip;
        }

        std::vector<fs::path> sortedEntries(const fs::path& directory)
        {
            std::vector<fs::path> entries;
            std::error_code error;
            for (fs::directory_iterator it(directory, error), end; !error && it != end; it.increment(error))
            {
                entries.push_back(it->path());
            }
            std::sort(entries.begin(), entries.end());
            return entries;
        }
    }

    std::vector<DiscoveredSensor> discoverSysfsSensors(const std::string& sysRoot)
    {
        std::vector<DiscoveredSensor> result;
        std::set<std::string> ids;
        std::set<std::string> mirroredZones; // thermal zones that also appear in hwmon
        std::set<std::string> chips;

        for (const auto& hwmon : sortedEntries(sysRoot + "/class/hwmon"))
        {
            const std::string chip = utils::readTrimmedFile(hwmon / "name").value_or(hwmon.filename().string());
            std::error_code error;
            fs::path device = fs::canonical(hwmon / "device", error);
            if (error)
            {
                error.clear();
                device = fs::canonical(hwmon, error);
            }
            const std::string devicePath = device.string();
            chips.insert(chip);
            if (device.filename().string().starts_with("thermal_zone"))
            {
                mirroredZones.insert(device.filename().string());
            }

            // the serial number survives moving a drive to another slot
            std::string location;
            if (chip == "nvme")
            {
                location = utils::readTrimmedFile(devicePath + "/serial").value_or("");
            }
            else if (chip == "drivetemp")
            {
                location = utils::readTrimmedFile(devicePath + "/wwid").value_or("");
            }
            if (location.empty())
            {
                location = stableLocation(devicePath, sysRoot);
            }

            for (const auto& input : sortedEntries(hwmon))
            {
                const std::string file = input.filename().string();
                const bool fan = file.starts_with("fan");
                if ((!fan && !file.starts_with("temp")) || !file.ends_with("_input"))
                {
                    continue;
                }
                const std::string kind = fan ? "fan" : "temp";
                const std::string index = file.substr(kind.size(), file.size() - kind.size() - 6);
                const std::string base = (hwmon / (kind + index)).string();
                const std::string label = utils::readTrimmedFile(base + "_label").value_or("");

                DiscoveredSensor sensor;
                sensor.id = sanitized("hwmon:" + chip + ":" + location + ":" + kind + index);
                if (!ids.insert(sensor.id).second)
                {
                    continue;
                }
                if (fan)
                {
                    // the firmware fan of a laptop has no better name
                    const std::string number = index == "1" ? "" : " " + index;
                    sensor.name = !label.empty() ? label : (chip == "acpi_fan" ? "Fan" + number : "Fan " + index + " - " + chip);
                    sensor.category = SensorCategory::Fan;
                    sensor.source = "hwmon / " + chip + (label.empty() ? "" : " / " + label);
                    sensor.read = [path = input.string()] { return readRpm(path); };
                    result.push_back(std::move(sensor));
                    continue;
                }
                const std::string chipName = friendlyChipName(chip, devicePath);
                sensor.name = !label.empty() ? chipName + " - " + label : (index == "1" ? chipName : chipName + " - temp" + index);
                sensor.category = classify(chip, label, devicePath);
                sensor.source = "hwmon / " + chip + (label.empty() ? "" : " / " + label);
                if (sensor.category == SensorCategory::Storage)
                {
                    sensor.warning = 60.0;
                    sensor.critical = 75.0;
                }
                sensor.read = [path = input.string()] { return readCelsius(path); };
                result.push_back(std::move(sensor));
            }
        }

        std::map<std::string, int> zoneTypes;
        for (const auto& zone : sortedEntries(sysRoot + "/class/thermal"))
        {
            const std::string name = zone.filename().string();
            if (!name.starts_with("thermal_zone"))
            {
                continue;
            }
            const std::string type = utils::readTrimmedFile(zone / "type").value_or(name);
            const int occurrence = ++zoneTypes[type];
            const std::string tempPath = (zone / "temp").string();
            // coretemp already reports the package temperature
            if (mirroredZones.contains(name) || (type == "x86_pkg_temp" && chips.contains("coretemp")) || !utils::pathExists(tempPath))
            {
                continue;
            }
            DiscoveredSensor sensor;
            sensor.id = sanitized("thermal:" + type + (occurrence > 1 ? "#" + std::to_string(occurrence) : ""));
            sensor.name = type == "acpitz" ? "ACPI thermal zone" : type;
            sensor.category = classify(type, type, {});
            sensor.source = "thermal zone";
            sensor.read = [tempPath] { return readCelsius(tempPath); };
            result.push_back(std::move(sensor));
        }
        return result;
    }

    void makeNamesUnique(std::vector<DiscoveredSensor>& sensors)
    {
        std::map<std::string, int> total;
        for (const auto& sensor : sensors)
        {
            ++total[sensor.name];
        }
        std::map<std::string, int> used;
        for (auto& sensor : sensors)
        {
            if (total[sensor.name] > 1)
            {
                const int number = ++used[sensor.name];
                sensor.name += " (" + std::to_string(number) + ")";
            }
        }
    }
}
