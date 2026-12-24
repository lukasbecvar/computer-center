#include "ui/font.hpp"
#include <algorithm>
#include <cmath>

namespace computer_center::ui
{
    namespace
    {
        const fontdata::Glyph* lookup(const fontdata::Font& font, std::uint32_t codepoint) noexcept
        {
            // printable ASCII is contiguous at the start of the table
            if (codepoint >= 0x20 && codepoint < 0x7F)
            {
                return &font.glyphs[codepoint - 0x20];
            }
            const auto it = std::lower_bound(font.glyphs.begin(), font.glyphs.end(), codepoint, [](const fontdata::Glyph& glyph, std::uint32_t value) { return glyph.codepoint < value; });
            return it != font.glyphs.end() && it->codepoint == codepoint ? &*it : nullptr;
        }
    }

    std::uint32_t decodeUtf8(std::string_view text, std::size_t& index) noexcept
    {
        const auto byte = [&text](std::size_t position) { return static_cast<std::uint32_t>(static_cast<unsigned char>(text[position])); };
        const std::uint32_t first = byte(index);
        if (first < 0x80)
        {
            ++index;
            return first;
        }
        std::size_t extra = 0;
        std::uint32_t codepoint = 0;
        std::uint32_t minimum = 0;
        if ((first & 0xE0) == 0xC0)
        {
            extra = 1;
            codepoint = first & 0x1F;
            minimum = 0x80;
        }
        else if ((first & 0xF0) == 0xE0)
        {
            extra = 2;
            codepoint = first & 0x0F;
            minimum = 0x800;
        }
        else if ((first & 0xF8) == 0xF0)
        {
            extra = 3;
            codepoint = first & 0x07;
            minimum = 0x10000;
        }
        if (extra == 0 || index + extra >= text.size())
        {
            ++index;
            return kReplacementCharacter;
        }
        for (std::size_t offset = 1; offset <= extra; ++offset)
        {
            const std::uint32_t next = byte(index + offset);
            if ((next & 0xC0) != 0x80)
            {
                ++index;
                return kReplacementCharacter;
            }
            codepoint = (codepoint << 6) | (next & 0x3F);
        }
        index += extra + 1;
        return codepoint < minimum || codepoint > 0x10FFFF ? kReplacementCharacter : codepoint;
    }

    const fontdata::Font& fontForSize(float sizePx) noexcept
    {
        const auto fonts = fontdata::fonts();
        return *std::min_element(fonts.begin(), fonts.end(), [sizePx](const fontdata::Font& a, const fontdata::Font& b)
        {
            return std::fabs(a.size - sizePx) < std::fabs(b.size - sizePx);
        });
    }

    bool hasGlyph(const fontdata::Font& font, std::uint32_t codepoint) noexcept
    {
        return lookup(font, codepoint) != nullptr;
    }

    const fontdata::Glyph* findGlyph(const fontdata::Font& font, std::uint32_t codepoint) noexcept
    {
        // combining marks, zero-width characters, variation selectors
        if ((codepoint >= 0x300 && codepoint <= 0x36F) || (codepoint >= 0x200B && codepoint <= 0x200F) || (codepoint >= 0xFE00 && codepoint <= 0xFE0F) || codepoint == 0xFEFF)
        {
            return nullptr;
        }
        const auto* glyph = lookup(font, codepoint);
        return glyph != nullptr ? glyph : lookup(font, kReplacementCharacter);
    }

    void popUtf8Char(std::string& text)
    {
        while (!text.empty() && (static_cast<unsigned char>(text.back()) & 0xC0) == 0x80)
        {
            text.pop_back();
        }
        if (!text.empty())
        {
            text.pop_back();
        }
    }

    std::string singleLine(std::string_view text)
    {
        std::string result;
        result.reserve(text.size());
        for (const char c : text)
        {
            const auto value = static_cast<unsigned char>(c);
            if (value < 0x20 || value == 0x7F)
            {
                result += "\xEF\xBF\xBD";
            }
            else
            {
                result.push_back(c);
            }
        }
        return result;
    }
}
