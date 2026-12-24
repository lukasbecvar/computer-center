#pragma once

#include <SDL3/SDL_rect.h>
#include <algorithm>
#include <cstdint>

namespace computer_center::ui
{
    struct Color
    {
        std::uint8_t r = 255, g = 255, b = 255, a = 255;
        [[nodiscard]] bool operator==(const Color&) const = default;
    };

    [[nodiscard]] inline Color withAlpha(Color c, std::uint8_t a)
    {
        c.a = a;
        return c;
    }

    [[nodiscard]] inline Color mix(const Color& a, const Color& b, float t)
    {
        const auto lerp = [t](std::uint8_t x, std::uint8_t y)
        {
            return static_cast<std::uint8_t>(static_cast<float>(x) + (static_cast<float>(y) - static_cast<float>(x)) * t + 0.5F);
        };
        return Color{lerp(a.r, b.r), lerp(a.g, b.g), lerp(a.b, b.b), lerp(a.a, b.a)};
    }

    struct Rect
    {
        float x = 0, y = 0, w = 0, h = 0;

        [[nodiscard]] float right() const { return x + w; }
        [[nodiscard]] float bottom() const { return y + h; }
        [[nodiscard]] bool contains(float px, float py) const { return px >= x && px < x + w && py >= y && py < y + h; }
        [[nodiscard]] bool empty() const { return w <= 0.0F || h <= 0.0F; }
        [[nodiscard]] Rect inset(float dx, float dy) const { return Rect{x + dx, y + dy, std::max(0.0F, w - 2.0F * dx), std::max(0.0F, h - 2.0F * dy)}; }
        [[nodiscard]] SDL_FRect sdl() const { return SDL_FRect{x, y, w, h}; }

        [[nodiscard]] Rect intersect(const Rect& other) const
        {
            const float x0 = std::max(x, other.x);
            const float y0 = std::max(y, other.y);
            const float x1 = std::min(right(), other.right());
            const float y1 = std::min(bottom(), other.bottom());
            return Rect{x0, y0, std::max(0.0F, x1 - x0), std::max(0.0F, y1 - y0)};
        }
    };
}
