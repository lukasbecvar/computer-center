#pragma once

#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace computer_center
{
    // a voltage, current, power or battery charge the system can report without administrator rights
    struct ElectricalInput
    {
        std::string id; // the same after the device was reconnected
        std::string name;
        std::string unit; // V, A, W or %
        std::function<std::optional<double>()> read;
    };

    [[nodiscard]] std::vector<ElectricalInput> discoverElectricalInputs(const std::string& sysRoot = "/sys");
}
