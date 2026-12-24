#include "ui/chart.hpp"
#include "ui/widgets.hpp"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <limits>

namespace computer_center::ui
{
    namespace
    {
        struct Point
        {
            float x;
            float y;
            double value;
            double ago;
        };

        void drawDashedLine(Renderer& r, float x0, float x1, float y, const Color& c)
        {
            for (float x = x0; x < x1; x += 9.0F)
            {
                r.drawLineAA(x, y, std::min(x + 5.0F, x1), y, c, 1.2F);
            }
        }
    }

    void drawTimeSeriesChart(UiContext& ctx, const Rect& rect, const std::vector<ChartSeries>& series, const ChartOptions& options)
    {
        Renderer& r = ctx.r;
        const Theme& t = ctx.theme;
        const auto now = std::chrono::steady_clock::now();

        // the time axis grows with the data until it reaches the selected range
        double span = 60.0;
        for (const auto& item : series)
        {
            if (!item.samples.empty())
            {
                span = std::max(span, std::chrono::duration<double>(now - item.samples.front().t).count());
            }
        }
        if (options.windowSec > 0.0)
        {
            span = std::min(span, options.windowSec);
        }

        // value range of the visible samples
        double low = std::numeric_limits<double>::max();
        double high = std::numeric_limits<double>::lowest();
        for (const auto& item : series)
        {
            for (const auto& sample : item.samples)
            {
                if (std::chrono::duration<double>(now - sample.t).count() <= span && std::isfinite(sample.value))
                {
                    low = std::min(low, sample.value);
                    high = std::max(high, sample.value);
                }
            }
        }
        const bool hasData = low <= high;
        if (!hasData)
        {
            low = options.unit == Unit::Celsius ? 30.0 : 0.0;
            high = options.unit == Unit::Celsius ? 60.0 : std::max(1.0, options.minSpan);
        }
        const double dataLow = low;
        // pull in thresholds only when the data gets close
        const bool showWarn = options.warn > 0.0 && high >= options.warn - 15.0;
        const bool showCrit = options.crit > 0.0 && high >= options.crit - 10.0;
        if (showWarn)
        {
            high = std::max(high, options.warn + 2.0);
        }
        if (showCrit)
        {
            high = std::max(high, options.crit + 2.0);
        }
        const double margin = (high - low) * 0.12;
        high += margin;
        low -= margin;
        if (high - low < options.minSpan)
        {
            const double middle = (high + low) / 2.0;
            low = middle - options.minSpan / 2.0;
            high = middle + options.minSpan / 2.0;
        }
        if (dataLow >= 0.0)
        {
            low = std::max(low, 0.0);
        }
        low = options.fixedMin.value_or(low);
        high = std::max(options.fixedMax.value_or(high), low + 1e-6);
        const Axis axis = computeAxis(low, high, options.unit, rect.h < 150.0F ? 2 : 4);

        Rect plot = rect;
        if (!options.compact)
        {
            float labelWidth = 0.0F;
            for (int i = 0; i < axis.tickCount(); ++i)
            {
                labelWidth = std::max(labelWidth, r.textWidth(formatAxisValue(axis.min + i * axis.step, axis.step, options.unit), 11.0F));
            }
            const float left = std::max(30.0F, labelWidth + 10.0F);
            plot = Rect{rect.x + left, rect.y + 8.0F, rect.w - left - 8.0F, rect.h - 30.0F};
        }
        if (plot.w < 20.0F || plot.h < 10.0F)
        {
            return;
        }

        const auto yFor = [&](double value)
        {
            const double fraction = std::clamp((value - axis.min) / (axis.max - axis.min), 0.0, 1.0);
            return static_cast<float>(plot.bottom() - fraction * plot.h);
        };

        if (!options.compact)
        {
            for (int i = 0; i < axis.tickCount(); ++i)
            {
                const double value = axis.min + i * axis.step;
                const float y = std::round(yFor(value)) + 0.5F;
                r.drawLine(plot.x, y, plot.right(), y, withAlpha(t.border, 150));
                drawTextRight(r, plot.x - 8.0F, y - r.textHeight(11.0F) / 2.0F, formatAxisValue(value, axis.step, options.unit), t.textFaint, 11.0F);
            }
            const int ticks = plot.w < 260.0F ? 2 : 4;
            for (int i = 0; i <= ticks; ++i)
            {
                const float fraction = static_cast<float>(i) / static_cast<float>(ticks);
                const float x = plot.x + fraction * plot.w;
                const std::string label = formatRelativeTime(span * (1.0 - fraction));
                const float width = r.textWidth(label, 11.0F);
                const float tx = i == 0 ? x : (i == ticks ? x - width : x - width / 2.0F);
                r.drawText(label, tx, plot.bottom() + 6.0F, t.textFaint, 11.0F);
                if (i > 0 && i < ticks)
                {
                    r.drawLine(std::round(x) + 0.5F, plot.y, std::round(x) + 0.5F, plot.bottom(), withAlpha(t.border, 70));
                }
            }
            if (showWarn)
            {
                drawDashedLine(r, plot.x, plot.right(), yFor(options.warn), withAlpha(t.warn, 150));
            }
            if (showCrit)
            {
                drawDashedLine(r, plot.x, plot.right(), yFor(options.crit), withAlpha(t.crit, 170));
            }
        }

        // project and average to about one point per two pixels
        std::vector<std::vector<Point>> projected(series.size());
        bool drawable = false;
        for (std::size_t s = 0; s < series.size(); ++s)
        {
            auto& points = projected[s];
            int column = std::numeric_limits<int>::min();
            double sum = 0.0;
            double sumAgo = 0.0;
            int count = 0;
            const auto flush = [&]
            {
                if (count > 0)
                {
                    const double value = sum / count;
                    const double ago = sumAgo / count;
                    points.push_back(Point{plot.x + static_cast<float>((1.0 - ago / span) * plot.w), yFor(value), value, ago});
                }
                sum = sumAgo = 0.0;
                count = 0;
            };
            for (const auto& sample : series[s].samples)
            {
                const double ago = std::max(0.0, std::chrono::duration<double>(now - sample.t).count());
                if (ago > span || !std::isfinite(sample.value))
                {
                    continue;
                }
                const int current = static_cast<int>((1.0 - ago / span) * plot.w / 2.0);
                if (current != column)
                {
                    flush();
                    column = current;
                }
                sum += sample.value;
                sumAgo += ago;
                ++count;
            }
            flush();
            drawable = drawable || points.size() >= 2;
        }
        if (!drawable)
        {
            if (!options.compact)
            {
                drawTextCentered(r, plot, "Collecting data\xE2\x80\xA6", t.textDim, 13.0F);
            }
            return;
        }

        const auto colorFor = [&](std::size_t s, double value)
        {
            if (options.crit > 0.0 && value >= options.crit)
            {
                return t.crit;
            }
            if (options.warn > 0.0 && value >= options.warn)
            {
                return t.warn;
            }
            return series[s].color;
        };

        ctx.pushClip(Rect{plot.x - 1.0F, plot.y - 4.0F, plot.w + 6.0F, plot.h + 8.0F});
        // the first series is the most important one and ends up on top
        for (std::size_t index = series.size(); index-- > 0;)
        {
            const auto& points = projected[index];
            if (points.size() < 2)
            {
                continue;
            }
            std::vector<SDL_FPoint> line;
            std::vector<Color> colors;
            line.reserve(points.size());
            colors.reserve(points.size());
            for (const auto& point : points)
            {
                line.push_back(SDL_FPoint{point.x, point.y});
                colors.push_back(colorFor(index, point.value));
            }
            if (series[index].fill)
            {
                r.fillAreaGradient(line, plot.bottom(), withAlpha(series[index].color, 70), withAlpha(series[index].color, 0));
            }
            r.drawPolyline(line, colors, series[index].color, options.compact ? 1.6F : 2.0F);
            if (!options.compact)
            {
                const Color marker = colorFor(index, points.back().value);
                r.fillCircle(points.back().x, points.back().y, 7.0F, withAlpha(marker, 45));
                r.fillCircle(points.back().x, points.back().y, 3.5F, marker);
            }
        }
        ctx.popClip();

        if (options.compact || !ctx.hovered(plot))
        {
            return;
        }

        // crosshair with the values of all series at that time
        struct Row
        {
            std::string text;
            Color color;
        };
        std::vector<Row> rows;
        double ago = 0.0;
        float crossX = 0.0F;
        for (std::size_t s = 0; s < series.size(); ++s)
        {
            const auto& points = projected[s];
            if (points.empty())
            {
                continue;
            }
            const auto nearest = std::min_element(points.begin(), points.end(), [&ctx](const Point& a, const Point& b) { return std::fabs(a.x - ctx.mouseX()) < std::fabs(b.x - ctx.mouseX()); });
            if (rows.empty())
            {
                ago = nearest->ago;
                crossX = nearest->x;
                r.drawLine(std::round(crossX) + 0.5F, plot.y, std::round(crossX) + 0.5F, plot.bottom(), withAlpha(t.text, 60));
            }
            const Color color = colorFor(s, nearest->value);
            r.fillCircle(nearest->x, nearest->y, 5.5F, t.panel);
            r.fillCircle(nearest->x, nearest->y, 4.0F, color);
            const std::string value = formatValue(nearest->value, options.unit);
            rows.push_back(Row{series.size() > 1 ? series[s].label + "  " + value : value, color});
        }
        if (rows.empty())
        {
            return;
        }
        const std::string when = formatRelativeTime(ago);
        float w = r.textWidth(when, 11.0F);
        for (const auto& row : rows)
        {
            w = std::max(w, r.textWidth(row.text, 12.0F) + 12.0F);
        }
        w += 20.0F;
        const float h = 26.0F + 17.0F * static_cast<float>(rows.size());
        float x = crossX + 12.0F;
        if (x + w > plot.right())
        {
            x = crossX - 12.0F - w;
        }
        const float y = std::clamp(ctx.mouseY() - h - 10.0F, plot.y, std::max(plot.y, plot.bottom() - h));
        const Rect box{x, y, w, h};
        r.fillRoundRect(Rect{x, y + 2.0F, w, h}, 8.0F, Color{0, 0, 0, 90});
        r.fillRoundRect(box, 8.0F, t.panelAlt);
        r.strokeRoundRect(box, 8.0F, t.border, 1.0F);
        float rowY = y + 6.0F;
        for (const auto& row : rows)
        {
            r.fillCircle(x + 13.0F, rowY + 8.0F, 3.0F, row.color);
            r.drawText(row.text, x + 22.0F, rowY, t.text, 12.0F);
            rowY += 17.0F;
        }
        r.drawText(when, x + 10.0F, rowY, t.textDim, 11.0F);
    }

    float drawLegend(Renderer& r, float x, float y, const std::vector<ChartSeries>& series, Unit unit, const Theme& t)
    {
        for (const auto& item : series)
        {
            r.fillRoundRect(Rect{x, y + 5.0F, 8.0F, 4.0F}, 2.0F, item.color);
            x += 13.0F;
            r.drawText(item.label, x, y, t.textDim, 11.0F);
            x += r.textWidth(item.label, 11.0F) + 5.0F;
            const std::string value = item.samples.empty() ? "--" : formatValue(item.samples.back().value, unit);
            r.drawText(value, x, y, t.text, 11.0F);
            x += r.textWidth(value, 11.0F) + 16.0F;
        }
        return x;
    }
}
