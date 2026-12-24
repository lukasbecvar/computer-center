#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace computer_center::utils
{
    [[nodiscard]] std::optional<std::string> readFile(const std::string& path, std::size_t maxBytes = 8U * 1024U * 1024U);
    [[nodiscard]] std::optional<std::string> readTrimmedFile(const std::string& path);
    [[nodiscard]] std::optional<std::uint64_t> readU64File(const std::string& path);
    [[nodiscard]] std::optional<std::string> readSymlink(const std::string& path);
    [[nodiscard]] bool pathExists(const std::string& path) noexcept;
    [[nodiscard]] std::string xdgConfigDir();
    [[nodiscard]] std::string xdgDataDir();
    [[nodiscard]] std::string homeDirectory();
    [[nodiscard]] bool ensureDirectory(const std::string& path, std::string& error);
    [[nodiscard]] bool writeFileAtomic(const std::string& path, std::string_view content, std::string& error);
}
