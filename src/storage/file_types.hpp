#pragma once

#include <string>
#include <string_view>

namespace computer_center::storage
{
    enum class FileCategory
    {
        Video,
        Image,
        Audio,
        Archive,
        Document,
        Code,
        Executable, // programs, libraries and packages
        DiskImage,
        Database,
        Other
    };
    inline constexpr int kFileCategoryCount = 10;

    [[nodiscard]] const char* categoryName(FileCategory category) noexcept;
    // lower case extension without the dot; empty when the name has no usable one
    [[nodiscard]] std::string fileExtension(std::string_view name);
    [[nodiscard]] FileCategory categoryForExtension(std::string_view extension);
}
