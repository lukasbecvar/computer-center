#include "ui/icons.hpp"
#include <algorithm>
#include <numbers>

namespace computer_center::ui
{
    void drawIcon(Renderer& r, const Rect& rect, Icon icon, const Color& c)
    {
        // all icons are designed on a 24 x 24 grid
        const float scale = std::min(rect.w, rect.h) / 24.0F;
        const float stroke = std::max(1.2F, 1.7F * scale);
        const auto line = [&](std::vector<SDL_FPoint> points)
        {
            for (auto& point : points)
            {
                point = {rect.x + point.x * scale, rect.y + point.y * scale};
            }
            r.drawPolyline(points, {}, c, stroke);
        };
        const auto box = [&](float x, float y, float w, float h, float radius) { r.strokeRoundRect(Rect{rect.x + x * scale, rect.y + y * scale, w * scale, h * scale}, radius * scale, c, stroke); };
        const auto dot = [&](float x, float y, float radius) { r.fillCircle(rect.x + x * scale, rect.y + y * scale, radius * scale, c); };
        const auto arc = [&](float x, float y, float rx, float ry, float from, float to)
        {
            std::vector<SDL_FPoint> points;
            constexpr int kSteps = 24;
            for (int i = 0; i <= kSteps; ++i)
            {
                const float angle = (from + (to - from) * static_cast<float>(i) / kSteps) * std::numbers::pi_v<float> / 180.0F;
                points.push_back({x + rx * SDL_cosf(angle), y + ry * SDL_sinf(angle)});
            }
            line(std::move(points));
        };
        switch (icon)
        {
            case Icon::Computer:
                box(4.0F, 5.0F, 16.0F, 11.0F, 2.0F);
                line({{2.0F, 19.0F}, {22.0F, 19.0F}});
                break;
            case Icon::Cpu:
                box(6.0F, 6.0F, 12.0F, 12.0F, 2.0F);
                box(9.5F, 9.5F, 5.0F, 5.0F, 1.0F);
                for (const float pin : {9.0F, 12.0F, 15.0F})
                {
                    line({{pin, 2.5F}, {pin, 6.0F}});
                    line({{pin, 18.0F}, {pin, 21.5F}});
                    line({{2.5F, pin}, {6.0F, pin}});
                    line({{18.0F, pin}, {21.5F, pin}});
                }
                break;
            case Icon::Gpu:
                line({{3.0F, 4.0F}, {3.0F, 20.0F}});
                box(3.0F, 6.5F, 18.5F, 10.0F, 1.5F);
                arc(9.0F, 11.5F, 2.6F, 2.6F, 0.0F, 360.0F);
                arc(16.0F, 11.5F, 2.6F, 2.6F, 0.0F, 360.0F);
                line({{7.0F, 16.5F}, {7.0F, 19.0F}, {14.0F, 19.0F}, {14.0F, 16.5F}});
                break;
            case Icon::Memory:
                box(2.5F, 7.0F, 19.0F, 9.0F, 1.5F);
                for (const float chip : {6.0F, 10.5F, 15.0F})
                {
                    box(chip, 9.5F, 3.0F, 4.0F, 0.5F);
                }
                for (const float pin : {6.0F, 9.0F, 12.0F, 15.0F, 18.0F})
                {
                    line({{pin, 16.0F}, {pin, 19.0F}});
                }
                break;
            case Icon::Battery:
                box(2.5F, 7.0F, 17.0F, 10.0F, 2.0F);
                line({{22.0F, 10.5F}, {22.0F, 13.5F}});
                line({{11.8F, 8.8F}, {9.2F, 12.2F}, {12.8F, 12.2F}, {10.2F, 15.4F}});
                break;
            case Icon::Board:
                box(3.0F, 3.0F, 18.0F, 18.0F, 2.0F);
                box(7.0F, 7.0F, 6.0F, 6.0F, 1.0F);
                line({{17.0F, 7.0F}, {17.0F, 13.0F}});
                line({{7.0F, 17.0F}, {17.0F, 17.0F}});
                break;
            case Icon::Usb:
                line({{12.0F, 20.0F}, {12.0F, 4.0F}});
                line({{9.5F, 6.5F}, {12.0F, 3.5F}, {14.5F, 6.5F}});
                line({{12.0F, 16.5F}, {7.0F, 13.5F}, {7.0F, 10.5F}});
                line({{12.0F, 14.0F}, {17.0F, 11.5F}, {17.0F, 9.0F}});
                dot(12.0F, 20.0F, 2.2F);
                dot(7.0F, 10.0F, 1.7F);
                dot(17.0F, 8.5F, 1.7F);
                break;
            case Icon::System:
                arc(12.0F, 12.0F, 8.5F, 8.5F, 0.0F, 360.0F);
                arc(12.0F, 12.0F, 3.0F, 3.0F, 0.0F, 360.0F);
                arc(12.0F, 12.0F, 5.8F, 5.8F, 195.0F, 265.0F);
                break;
            case Icon::Kernel:
                line({{12.0F, 3.0F}, {20.0F, 7.5F}, {20.0F, 16.5F}, {12.0F, 21.0F}, {4.0F, 16.5F}, {4.0F, 7.5F}, {12.0F, 3.0F}});
                line({{4.0F, 7.5F}, {12.0F, 12.0F}, {20.0F, 7.5F}});
                line({{12.0F, 12.0F}, {12.0F, 21.0F}});
                break;
            case Icon::Power:
                arc(12.0F, 13.0F, 8.0F, 8.0F, -50.0F, 230.0F);
                line({{12.0F, 3.0F}, {12.0F, 12.0F}});
                break;
            case Icon::Desktop:
                box(3.0F, 4.0F, 18.0F, 12.0F, 2.0F);
                line({{12.0F, 16.0F}, {12.0F, 20.0F}});
                line({{8.0F, 20.0F}, {16.0F, 20.0F}});
                break;
            case Icon::Globe:
                arc(12.0F, 12.0F, 8.5F, 8.5F, 0.0F, 360.0F);
                arc(12.0F, 12.0F, 3.8F, 8.5F, 0.0F, 360.0F);
                line({{3.5F, 12.0F}, {20.5F, 12.0F}});
                break;
            case Icon::Parameters:
                line({{5.0F, 7.0F}, {10.0F, 12.0F}, {5.0F, 17.0F}});
                line({{12.5F, 17.5F}, {19.5F, 17.5F}});
                break;
        }
    }

    void drawIconTile(Renderer& r, const Rect& rect, Icon icon, const Color& c)
    {
        r.fillRoundRect(rect, rect.w * 0.24F, withAlpha(c, 32));
        drawIcon(r, rect.inset(rect.w * 0.22F, rect.h * 0.22F), icon, c);
    }
}
