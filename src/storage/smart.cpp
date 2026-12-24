#include "storage/smart.hpp"
#include "utils/format.hpp"
#include <nlohmann/json.hpp>
#include <algorithm>
#include <cctype>
#include <cmath>
#include <map>

namespace computer_center::storage
{
    namespace
    {
        using Json = nlohmann::json;

        // walks nested objects; null when any part is missing
        const Json& at(const Json& json, std::initializer_list<const char*> path)
        {
            static const Json missing;
            const Json* current = &json;
            for (const char* key : path)
            {
                if (!current->is_object())
                {
                    return missing;
                }
                const auto it = current->find(key);
                if (it == current->end())
                {
                    return missing;
                }
                current = &*it;
            }
            return *current;
        }

        std::string text(const Json& json)
        {
            return json.is_string() ? json.get<std::string>() : std::string{};
        }

        std::optional<double> number(const Json& json)
        {
            return json.is_number() ? std::optional<double>(json.get<double>()) : std::nullopt;
        }

        std::optional<std::uint64_t> counter(const Json& json)
        {
            const auto value = number(json);
            if (!value.has_value() || *value < 0.0 || *value > 1.8e19)
            {
                return std::nullopt;
            }
            return json.is_number_integer() ? json.get<std::uint64_t>() : static_cast<std::uint64_t>(*value);
        }

        std::optional<int> smallNumber(const Json& json)
        {
            const auto value = number(json);
            return value.has_value() && std::fabs(*value) < 1e6 ? std::optional<int>(static_cast<int>(*value)) : std::nullopt;
        }

        // "power_on_hours" -> "Power on hours"
        std::string humanName(std::string name)
        {
            std::replace(name.begin(), name.end(), '_', ' ');
            if (!name.empty())
            {
                name.front() = static_cast<char>(std::toupper(static_cast<unsigned char>(name.front())));
            }
            return name;
        }

        void parseNvme(const Json& log, SmartReport& report)
        {
            constexpr double kDataUnit = 512.0 * 1000.0; // NVMe counts in thousands of 512 byte blocks
            report.wearPercent = number(at(log, {"percentage_used"}));
            if (const auto units = number(at(log, {"data_units_read"})))
            {
                report.bytesRead = static_cast<std::uint64_t>(*units * kDataUnit);
            }
            if (const auto units = number(at(log, {"data_units_written"})))
            {
                report.bytesWritten = static_cast<std::uint64_t>(*units * kDataUnit);
            }
            report.errors = counter(at(log, {"media_errors"}));
            const double spare = number(at(log, {"available_spare"})).value_or(100.0);
            const double spareThreshold = number(at(log, {"available_spare_threshold"})).value_or(0.0);
            for (const auto& [key, value] : log.items())
            {
                if (!value.is_number())
                {
                    continue; // per-sensor temperature list
                }
                SmartAttribute attribute;
                attribute.name = humanName(key);
                attribute.value = value.dump();
                const double raw = value.get<double>();
                if (key == "critical_warning" && raw > 0.0)
                {
                    attribute.state = AttributeState::Failed;
                }
                else if (key == "media_errors" && raw > 0.0)
                {
                    attribute.state = AttributeState::Warning;
                }
                else if (key == "percentage_used")
                {
                    attribute.value += " %";
                    attribute.state = raw >= 100.0 ? AttributeState::Failed : (raw >= 80.0 ? AttributeState::Warning : AttributeState::Good);
                }
                else if (key == "available_spare")
                {
                    attribute.value += " %";
                    attribute.threshold = static_cast<int>(spareThreshold);
                    attribute.state = spare < spareThreshold ? AttributeState::Failed : AttributeState::Good;
                }
                else if (key == "available_spare_threshold")
                {
                    attribute.value += " %";
                }
                else if (key == "temperature")
                {
                    attribute.value += " \xC2\xB0""C";
                }
                else if (key == "data_units_read" || key == "data_units_written")
                {
                    attribute.value += " (" + utils::formatBytes(static_cast<std::uint64_t>(raw * kDataUnit)) + ")";
                }
                report.attributes.push_back(std::move(attribute));
            }
        }

        void parseAta(const Json& json, SmartReport& report)
        {
            // vendors use different attributes for the remaining life of an SSD
            static const std::map<int, bool> remainingLife = {{169, true}, {173, true}, {177, true}, {202, true}, {231, true}, {233, true}};
            const double block = number(at(json, {"logical_block_size"})).value_or(512.0);
            std::uint64_t badSectors = 0;
            bool haveBadSectors = false;
            for (const auto& item : at(json, {"ata_smart_attributes", "table"}))
            {
                const int id = smallNumber(at(item, {"id"})).value_or(0);
                SmartAttribute attribute;
                attribute.id = std::to_string(id);
                attribute.name = text(at(item, {"name"}));
                std::replace(attribute.name.begin(), attribute.name.end(), '_', ' ');
                attribute.value = text(at(item, {"raw", "string"}));
                attribute.normalized = smallNumber(at(item, {"value"}));
                attribute.worst = smallNumber(at(item, {"worst"}));
                attribute.threshold = smallNumber(at(item, {"thresh"}));
                const auto raw = counter(at(item, {"raw", "value"}));
                const std::string failed = text(at(item, {"when_failed"}));
                if (failed == "now")
                {
                    attribute.state = AttributeState::Failed;
                }
                else if (!failed.empty())
                {
                    attribute.state = AttributeState::Warning;
                }
                // reallocated, pending and uncorrectable sectors
                if (id == 5 || id == 197 || id == 198)
                {
                    haveBadSectors = true;
                    if (raw.has_value() && *raw > 0)
                    {
                        // pending sectors are usually counted by 198 as well
                        badSectors += id == 198 ? 0 : *raw;
                        if (attribute.state == AttributeState::Good)
                        {
                            attribute.state = AttributeState::Warning;
                        }
                    }
                }
                std::string lower = attribute.name;
                std::transform(lower.begin(), lower.end(), lower.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
                const bool wearName = lower.find("wear") != std::string::npos || lower.find("life") != std::string::npos || lower.find("lifetime") != std::string::npos;
                if (remainingLife.contains(id) && wearName && attribute.normalized.has_value() && *attribute.normalized <= 100 && !report.wearPercent.has_value())
                {
                    report.wearPercent = 100.0 - *attribute.normalized;
                }
                if (raw.has_value() && (id == 241 || id == 242))
                {
                    double unit = block;
                    if (lower.find("gib") != std::string::npos)
                    {
                        unit = 1024.0 * 1024.0 * 1024.0;
                    }
                    else if (lower.find("32mib") != std::string::npos)
                    {
                        unit = 32.0 * 1024.0 * 1024.0;
                    }
                    auto& target = id == 241 ? report.bytesWritten : report.bytesRead;
                    target = static_cast<std::uint64_t>(static_cast<double>(*raw) * unit);
                }
                report.attributes.push_back(std::move(attribute));
            }
            // the standardised statistics are more reliable than vendor attributes
            for (const auto& page : at(json, {"ata_device_statistics", "pages"}))
            {
                for (const auto& entry : at(page, {"table"}))
                {
                    const std::string name = text(at(entry, {"name"}));
                    const auto value = counter(at(entry, {"value"}));
                    if (!value.has_value())
                    {
                        continue;
                    }
                    if (name == "Logical Sectors Written")
                    {
                        report.bytesWritten = static_cast<std::uint64_t>(static_cast<double>(*value) * block);
                    }
                    else if (name == "Logical Sectors Read")
                    {
                        report.bytesRead = static_cast<std::uint64_t>(static_cast<double>(*value) * block);
                    }
                    else if (name == "Percentage Used Endurance Indicator")
                    {
                        report.wearPercent = static_cast<double>(*value);
                    }
                }
            }
            if (haveBadSectors)
            {
                report.errors = badSectors;
            }
        }

        void parseScsi(const Json& json, SmartReport& report)
        {
            report.wearPercent = number(at(json, {"scsi_percentage_used_endurance_indicator"}));
            report.errors = counter(at(json, {"scsi_grown_defect_list"}));
            for (const char* direction : {"read", "write"})
            {
                const auto& log = at(json, {"scsi_error_counter_log", direction});
                const std::string gigabytes = text(at(log, {"gigabytes_processed"}));
                if (!gigabytes.empty())
                {
                    try
                    {
                        const auto bytes = static_cast<std::uint64_t>(std::stod(gigabytes) * 1e9);
                        (std::string(direction) == "read" ? report.bytesRead : report.bytesWritten) = bytes;
                    }
                    catch (const std::exception&)
                    {
                        // leave the value unknown
                    }
                }
                if (const auto& value = at(log, {"total_uncorrected_errors"}); value.is_number())
                {
                    SmartAttribute attribute;
                    attribute.name = std::string("Uncorrected ") + direction + " errors";
                    attribute.value = value.dump();
                    attribute.state = value.get<double>() > 0.0 ? AttributeState::Warning : AttributeState::Good;
                    report.attributes.push_back(std::move(attribute));
                }
            }
            if (report.errors.has_value())
            {
                report.attributes.push_back(SmartAttribute{{}, "Grown defects", std::to_string(*report.errors), {}, {}, {}, *report.errors > 0 ? AttributeState::Warning : AttributeState::Good});
            }
        }
    }

    SmartReport parseSmartJson(const std::string& content, int exitCode)
    {
        SmartReport report;
        const Json json = Json::parse(content, nullptr, false);
        if (json.is_discarded() || !json.is_object())
        {
            report.message = "smartctl returned no readable data";
            return report;
        }
        if (const auto& error = at(json, {"helper_error"}); error.is_string())
        {
            report.message = error.get<std::string>();
            return report;
        }

        std::string messages;
        for (const auto& item : at(json, {"smartctl", "messages"}))
        {
            const std::string message = text(at(item, {"string"}));
            if (message.find("STANDBY") != std::string::npos || message.find("SLEEP") != std::string::npos)
            {
                report.status = SmartStatus::Standby;
                report.message = "The drive is in standby and was not woken up";
            }
            messages += (messages.empty() || message.empty() ? "" : "; ") + message;
        }
        report.device = text(at(json, {"device", "name"}));
        report.protocol = text(at(json, {"device", "protocol"}));
        report.model = text(at(json, {"model_name"}));
        if (report.model.empty())
        {
            report.model = text(at(json, {"scsi_model_name"}));
        }
        report.serial = text(at(json, {"serial_number"}));
        report.firmware = text(at(json, {"firmware_version"}));
        if (report.status == SmartStatus::Standby)
        {
            return report;
        }

        if (const auto& passed = at(json, {"smart_status", "passed"}); passed.is_boolean())
        {
            report.passed = passed.get<bool>();
        }
        report.temperatureC = number(at(json, {"temperature", "current"}));
        report.powerOnHours = counter(at(json, {"power_on_time", "hours"}));
        report.powerCycles = counter(at(json, {"power_cycle_count"}));
        if (const auto& log = at(json, {"nvme_smart_health_information_log"}); log.is_object())
        {
            parseNvme(log, report);
        }
        else if (at(json, {"ata_smart_attributes", "table"}).is_array())
        {
            parseAta(json, report);
        }
        else if (at(json, {"scsi_error_counter_log"}).is_object() || at(json, {"scsi_grown_defect_list"}).is_number())
        {
            parseScsi(json, report);
        }

        const int status = smallNumber(at(json, {"smartctl", "exit_status"})).value_or(exitCode);
        constexpr int kOpenFailed = 1 << 1;
        const bool hasData = report.passed.has_value() || !report.attributes.empty();
        if (!hasData)
        {
            const auto& available = at(json, {"smart_support", "available"});
            const bool unsupported = (available.is_boolean() && !available.get<bool>()) || (status & kOpenFailed) == 0;
            report.status = unsupported ? SmartStatus::Unsupported : SmartStatus::Error;
            report.message = !messages.empty() ? messages : (unsupported ? "This device does not provide SMART data" : "The device could not be opened");
            return report;
        }

        report.status = SmartStatus::Ok;
        constexpr std::pair<int, const char*> findings[] = {
            {1 << 3, "The drive reports that it is failing"},
            {1 << 4, "Attributes are at or below their failure threshold"},
            {1 << 5, "Attributes were below their threshold in the past"},
            {1 << 6, "The error log of the drive contains entries"},
            {1 << 7, "The self-test log contains errors"},
        };
        for (const auto& [bit, message] : findings)
        {
            if ((status & bit) != 0)
            {
                report.warnings.emplace_back(message);
            }
        }
        return report;
    }
}
