#pragma once

#include "ui/context.hpp"
#include "ui/units.hpp"
#include "utils/history.hpp"
#include <optional>
#include <string>
#include <vector>

namespace computer_center::ui
{
    struct ChartSeries
    {
        std::string label;
        Color color;
        std::vector<HistorySample> samples;
        bool fill = true;
    };

    struct ChartOptions
    {
        Unit unit = Unit::Percent;
        double windowSec = 0.0; // visible time span ending "now", shorter while there is less data; 0 = everything
        std::optional<double> fixedMin;
        std::optional<double> fixedMax;
        double minSpan = 0.0; // smallest value range, so that noise does not fill the chart
        double warn = 0.0; // <= 0 means no threshold
        double crit = 0.0;
        bool compact = false; // sparkline without axes and labels
    };

    void drawTimeSeriesChart(UiContext& ctx, const Rect& rect, const std::vector<ChartSeries>& series, const ChartOptions& options);
    // coloured labels with the current value of each series; returns the end position
    float drawLegend(Renderer& r, float x, float y, const std::vector<ChartSeries>& series, Unit unit, const Theme& t);
}
