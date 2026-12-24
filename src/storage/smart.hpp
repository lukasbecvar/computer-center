#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace computer_center::storage
{
    enum class SmartStatus
    {
        Ok,
        Standby, // the drive sleeps and was left alone
        Unsupported, // the device has no SMART data
        Error // see message
    };

    enum class AttributeState
    {
        Good,
        Warning,
        Failed
    };

    struct SmartAttribute
    {
        std::string id; // ATA attribute number, empty for NVMe
        std::string name;
        std::string value; // raw value as text
        std::optional<int> normalized;
        std::optional<int> worst;
        std::optional<int> threshold;
        AttributeState state = AttributeState::Good;
    };

    struct SmartReport
    {
        SmartStatus status = SmartStatus::Error;
        std::string message; // why there are no data
        std::vector<std::string> warnings; // findings of smartctl (exit status bits 3-7)
        std::string device;
        std::string model;
        std::string serial;
        std::string firmware;
        std::string protocol; // NVMe, ATA, SCSI
        std::optional<bool> passed;
        std::optional<double> temperatureC;
        std::optional<double> wearPercent; // used up endurance; 100 = design life reached
        std::optional<std::uint64_t> powerOnHours;
        std::optional<std::uint64_t> powerCycles;
        std::optional<std::uint64_t> bytesRead;
        std::optional<std::uint64_t> bytesWritten;
        std::optional<std::uint64_t> errors; // media errors, reallocated and pending sectors
        std::vector<SmartAttribute> attributes;
    };

    // output of smartctl --json=c, bits 3 to 7 of the exit status are findings about the drive, not failures
    [[nodiscard]] SmartReport parseSmartJson(const std::string& json, int exitCode);
}
