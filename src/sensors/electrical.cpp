#include "sensors/electrical.hpp"
#include "utils/fs.hpp"
#include "utils/parse.hpp"
#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <map>
#include <string_view>

namespace computer_center
{
    namespace fs = std::filesystem;

    namespace
    {
        struct Kind
        {
            std::string_view prefix;
            const char* word;
            const char* unit;
            double divisor;
            double largest; // anything above is a fault of the driver
        };
        constexpr Kind kKinds[] = {
            {"in", "voltage", "V", 1e3, 1000.0},
            {"curr", "current", "A", 1e3, 1000.0},
            {"power", "power", "W", 1e6, 5000.0},
        };

        std::vector<fs::path> sorted(const fs::path& directory)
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

        std::optional<double> readScaled(const std::string& path, double divisor, double largest)
        {
            const auto text = utils::readTrimmedFile(path);
            std::int64_t raw = 0;
            if (!text.has_value() || !utils::parseI64(*text, raw))
            {
                return std::nullopt;
            }
            const double value = static_cast<double>(raw) / divisor;
            return value < -largest || value > largest ? std::nullopt : std::optional<double>(value);
        }

        std::string deviceName(const std::string& chip, const fs::path& hwmon)
        {
            if (chip.starts_with("BAT"))
            {
                return "Battery " + chip;
            }
            if (chip.starts_with("ucsi"))
            {
                return "USB-C";
            }
            if (chip == "amdgpu" || chip == "nouveau" || chip == "xe" || chip == "i915")
            {
                return "GPU";
            }
            // mice and headsets
            const auto model = utils::readTrimmedFile(hwmon / "device/model_name").value_or("");
            return model.empty() ? chip : model;
        }
    }

    std::vector<ElectricalInput> discoverElectricalInputs(const std::string& sysRoot)
    {
        std::vector<ElectricalInput> result;
        for (const auto& hwmon : sorted(sysRoot + "/class/hwmon"))
        {
            const std::string chip = utils::readTrimmedFile(hwmon / "name").value_or(hwmon.filename().string());
            const std::string device = deviceName(chip, hwmon);
            for (const auto& input : sorted(hwmon))
            {
                const std::string file = input.filename().string();
                for (const auto& kind : kKinds)
                {
                    const auto suffix = file.rfind('_');
                    if (!file.starts_with(kind.prefix) || suffix == std::string::npos || suffix <= kind.prefix.size())
                    {
                        continue;
                    }
                    const std::string index = file.substr(kind.prefix.size(), suffix - kind.prefix.size());
                    const std::string ending = file.substr(suffix);
                    const std::string base = (hwmon / file.substr(0, suffix)).string();
                    const bool number = std::all_of(index.begin(), index.end(), [](char c) { return c >= '0' && c <= '9'; });
                    // graphics cards report an average instead of the current power
                    const bool wanted = ending == "_input" || (ending == "_average" && kind.prefix == "power" && !utils::pathExists(base + "_input"));
                    if (!number || !wanted)
                    {
                        continue;
                    }
                    const std::string label = utils::readTrimmedFile(base + "_label").value_or("");
                    const bool first = index == (kind.prefix == "in" ? "0" : "1");
                    ElectricalInput item;
                    item.name = device + " " + (label.empty() ? "" : label + " ") + kind.word + (label.empty() && !first ? " " + index : "");
                    item.unit = kind.unit;
                    item.read = [path = input.string(), divisor = kind.divisor, largest = kind.largest] { return readScaled(path, divisor, largest); };
                    result.push_back(std::move(item));
                }
            }
            if (const std::string capacity = (hwmon / "device/capacity").string(); utils::pathExists(capacity))
            {
                result.push_back({"", device + " charge", "%", [capacity] { return readScaled(capacity, 1.0, 100.0); }});
            }
        }
        // the name identifies the input, the numbers of hwmon change when devices come and go
        std::map<std::string, int> used;
        for (auto& item : result)
        {
            const int number = ++used[item.name];
            item.name += number > 1 ? " (" + std::to_string(number) + ")" : "";
            item.id = item.name;
        }
        return result;
    }
}
