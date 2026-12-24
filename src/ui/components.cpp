#include "ui/components.hpp"
#include "ui/widgets.hpp"
#include <algorithm>
#include <cmath>

namespace computer_center::ui
{
    void linkPanel(UiContext& ctx, const Rect& rect, std::string_view title, const std::function<void()>& onOpen)
    {
        Renderer& r = ctx.r;
        const Theme& t = ctx.theme;
        const bool hover = onOpen && ctx.hovered(rect);
        r.fillRoundRect(rect, t.radius, hover ? mix(t.panel, t.panelAlt, 0.6F) : t.panel);
        r.strokeRoundRect(rect, t.radius, hover ? mix(t.border, t.accent, 0.35F) : t.borderSoft, 1.0F);
        r.drawText(title, rect.x + 18.0F, rect.y + 14.0F, t.textDim, 13.0F);
        if (onOpen)
        {
            if (hover)
            {
                drawTextRight(r, rect.right() - 16.0F, rect.y + 14.0F, "\xE2\x86\x92", t.accent, 13.0F);
            }
            ctx.addHit(rect, [onOpen](const MouseClick&) { onOpen(); });
        }
    }

    void metricCard(UiContext& ctx, const Rect& rect, const MetricCard& card)
    {
        Renderer& r = ctx.r;
        const Theme& t = ctx.theme;
        linkPanel(ctx, rect, card.title, card.onOpen);
        const float x = rect.x + 18.0F;
        const float right = rect.right() - 18.0F;
        const std::string value = fitText(r, card.value, rect.w - 36.0F, 22.0F);
        r.drawText(value, x, rect.y + 36.0F, t.text, 22.0F);
        if (!card.badge.empty())
        {
            const float pill = pillWidth(r, card.badge, 20.0F);
            const float pillX = x + r.textWidth(value, 22.0F) + 12.0F;
            if (pillX + pill <= right)
            {
                drawPill(r, pillX, rect.y + 40.0F, 20.0F, card.badge, card.badgeColor, withAlpha(card.badgeColor, 26));
            }
        }
        float y = rect.y + 68.0F;
        for (const auto& line : card.details)
        {
            r.drawText(fitText(r, line, rect.w - 36.0F, 11.0F), x, y, t.textDim, 11.0F);
            y += 16.0F;
        }
        const Rect plot{rect.x + 1.0F, y + 6.0F, rect.w - 2.0F, rect.bottom() - y - 12.0F};
        if (plot.h >= 16.0F)
        {
            ChartOptions options = card.chart;
            options.compact = true;
            drawTimeSeriesChart(ctx, plot, card.series, options);
        }
    }

    void stackedBar(UiContext& ctx, const Rect& rect, const std::vector<StackSegment>& segments, double total)
    {
        Renderer& r = ctx.r;
        const Theme& t = ctx.theme;
        r.fillRoundRect(rect, 6.0F, t.track);
        if (total <= 0.0)
        {
            return;
        }
        float x = rect.x;
        for (std::size_t i = 0; i < segments.size(); ++i)
        {
            const auto& segment = segments[i];
            const float w = static_cast<float>(std::clamp(segment.value / total, 0.0, 1.0)) * rect.w;
            if (w < 0.5F)
            {
                continue;
            }
            const Rect part{x, rect.y, std::min(w, rect.right() - x), rect.h};
            const bool hover = ctx.hovered(part);
            // clip keeps the outer corners round while inner edges stay straight
            ctx.pushClip(part);
            r.fillRoundRect(rect, 6.0F, hover ? mix(segment.color, Color{255, 255, 255, 255}, 0.12F) : segment.color);
            ctx.popClip();
            if (x > rect.x)
            {
                r.fillRect(Rect{x, rect.y, 1.0F, rect.h}, t.panel);
            }
            if (hover)
            {
                ctx.setTooltip(segment.label + "  " + segment.text);
            }
            x += w;
        }
    }

    float stackedLegend(UiContext& ctx, const Rect& rect, const std::vector<StackSegment>& segments)
    {
        Renderer& r = ctx.r;
        float x = rect.x;
        float y = rect.y;
        for (const auto& segment : segments)
        {
            const float w = 14.0F + r.textWidth(segment.label, 12.0F) + 6.0F + r.textWidth(segment.text, 12.0F) + 20.0F;
            if (x > rect.x && x + w > rect.right() + 20.0F)
            {
                x = rect.x;
                y += 20.0F;
            }
            r.fillRoundRect(Rect{x, y + 4.0F, 8.0F, 8.0F}, 2.5F, segment.color);
            r.drawText(segment.label, x + 14.0F, y, ctx.theme.textDim, 12.0F);
            r.drawText(segment.text, x + 20.0F + r.textWidth(segment.label, 12.0F), y, ctx.theme.text, 12.0F);
            x += w;
        }
        return y + 20.0F - rect.y;
    }

    namespace
    {
        constexpr float kCoreCellHeight = 46.0F;
        constexpr float kCoreGap = 8.0F;

        int coreColumns(float width, std::size_t cores)
        {
            const int fitting = std::max(1, static_cast<int>((width + kCoreGap) / (100.0F + kCoreGap)));
            // prefer rows of equal length: 16 threads look better as 8+8 than as 9+7
            for (int columns = std::min(fitting, static_cast<int>(cores)); columns > fitting / 2; --columns)
            {
                if (columns > 0 && cores % static_cast<std::size_t>(columns) == 0)
                {
                    return columns;
                }
            }
            return fitting;
        }
    }

    float coreGridHeight(float width, std::size_t cores)
    {
        if (cores == 0)
        {
            return 0.0F;
        }
        const auto columns = static_cast<std::size_t>(coreColumns(width, cores));
        const auto rows = static_cast<float>((cores + columns - 1) / columns);
        return rows * kCoreCellHeight + (rows - 1.0F) * kCoreGap;
    }

    void coreGrid(UiContext& ctx, const Rect& rect, const std::vector<models::CpuCoreSnapshot>& cores)
    {
        Renderer& r = ctx.r;
        const Theme& t = ctx.theme;
        const int columns = coreColumns(rect.w, cores.size());
        const float w = (rect.w - kCoreGap * static_cast<float>(columns - 1)) / static_cast<float>(columns);
        for (std::size_t i = 0; i < cores.size(); ++i)
        {
            const auto& core = cores[i];
            const auto column = static_cast<float>(i % static_cast<std::size_t>(columns));
            const auto row = static_cast<float>(i / static_cast<std::size_t>(columns));
            const Rect cell{rect.x + column * (w + kCoreGap), rect.y + row * (kCoreCellHeight + kCoreGap), w, kCoreCellHeight};
            const double usage = core.usage.valid ? core.usage.total : 0.0;
            const auto heat = static_cast<std::uint8_t>(std::clamp(usage, 0.0, 100.0) * 0.55);
            r.fillRoundRect(cell, 7.0F, t.inset);
            r.fillRoundRect(cell, 7.0F, withAlpha(t.cpu, heat));
            r.strokeRoundRect(cell, 7.0F, t.borderSoft, 1.0F);
            r.drawText(std::to_string(core.index), cell.x + 10.0F, cell.y + 6.0F, t.textDim, 11.0F);
            char percent[16];
            std::snprintf(percent, sizeof(percent), "%.0f%%", usage);
            drawTextRight(r, cell.right() - 10.0F, cell.y + 5.0F, core.usage.valid ? percent : "--", t.text, 12.0F);
            if (core.frequencyMhz > 0.0)
            {
                r.drawText(formatValue(core.frequencyMhz, Unit::Megahertz), cell.x + 10.0F, cell.y + 21.0F, t.textFaint, 11.0F);
            }
            drawBar(r, Rect{cell.x + 10.0F, cell.bottom() - 8.0F, cell.w - 20.0F, 3.0F}, usage / 100.0, t.cpu, t);
        }
    }
}
