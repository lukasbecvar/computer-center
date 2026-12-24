#pragma once

#include "models/pressure.hpp"
#include <string>
#include <string_view>

namespace computer_center::collectors
{
    [[nodiscard]] models::PressureInfo parsePressure(std::string_view content);
    [[nodiscard]] models::PressureInfo readPressure(const std::string& path);
}
