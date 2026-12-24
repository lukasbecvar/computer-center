#pragma once

#include "models/cpu.hpp"
#include "ui/chart.hpp"
#include "ui/context.hpp"
#include <functional>
#include <string>
#include <vector>

namespace computer_center::ui
{
    // card with a title, a large value and a small chart; the whole card is a link
    struct MetricCard
    {
        std::string title;
        std::string value;
        std::string badge; // short text right of the value
        Color badgeColor;
        std::vector<std::string> details; // lines below the value
        std::vector<ChartSeries> series;
        ChartOptions chart;
        std::function<void()> onOpen;
    };
    void metricCard(UiContext& ctx, const Rect& rect, const MetricCard& card);

    // panel with a title that lights up and shows an arrow when it leads somewhere
    void linkPanel(UiContext& ctx, const Rect& rect, std::string_view title, const std::function<void()>& onOpen);

    struct StackSegment
    {
        std::string label;
        double value = 0.0;
        Color color;
        std::string text; // formatted value for legend and tooltip
    };
    void stackedBar(UiContext& ctx, const Rect& rect, const std::vector<StackSegment>& segments, double total);
    // legend entries in rows; returns the used height
    float stackedLegend(UiContext& ctx, const Rect& rect, const std::vector<StackSegment>& segments);

    [[nodiscard]] float coreGridHeight(float width, std::size_t cores);
    void coreGrid(UiContext& ctx, const Rect& rect, const std::vector<models::CpuCoreSnapshot>& cores);
}
