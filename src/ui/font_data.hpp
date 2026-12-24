#pragma once

#include <cstdint>
#include <span>

namespace computer_center::ui::fontdata
{
    struct Glyph
    {
        std::uint32_t codepoint;
        std::int16_t xoff;
        std::int16_t yoff;
        std::uint16_t w;
        std::uint16_t h;
        std::uint16_t advance;
        std::uint16_t x;
        std::uint16_t y;
    };

    struct Font
    {
        float size;
        std::uint16_t height;
        std::uint16_t ascent;
        std::uint16_t atlasWidth;
        std::uint16_t atlasHeight;
        std::span<const Glyph> glyphs; // sorted by codepoint
        const std::uint8_t* alpha; // two 4-bit pixels per byte, low nibble first
    };

    [[nodiscard]] std::span<const Font> fonts() noexcept; // sorted by size
}
