#pragma once

#include "models/memory.hpp"
#include <string_view>

namespace computer_center::collectors
{
    class MemoryCollector
    {
        public:
            [[nodiscard]] models::MemorySnapshot collect() const;
            [[nodiscard]] static models::MemorySnapshot parse(std::string_view content);
    };
}
