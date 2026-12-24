#pragma once

#include "ui/font_data.hpp"
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

namespace computer_center::ui
{
    // returned for malformed UTF-8 and drawn as a placeholder box
    inline constexpr std::uint32_t kReplacementCharacter = 0xFFFD;

    // decodes one code point and advances the index past it
    [[nodiscard]] std::uint32_t decodeUtf8(std::string_view text, std::size_t& index) noexcept;
    // nearest rasterised size
    [[nodiscard]] const fontdata::Font& fontForSize(float sizePx) noexcept;
    // glyph of the code point, or the placeholder box; nullptr for zero-width characters
    [[nodiscard]] const fontdata::Glyph* findGlyph(const fontdata::Font& font, std::uint32_t codepoint) noexcept;
    [[nodiscard]] bool hasGlyph(const fontdata::Font& font, std::uint32_t codepoint) noexcept;
    void popUtf8Char(std::string& text);
    // control characters and line breaks (legal in file names) become visible placeholders
    [[nodiscard]] std::string singleLine(std::string_view text);
}
