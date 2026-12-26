#pragma once

#include <string>

namespace computer_center::ui
{
    enum class Unit
    {
        Percent,
        Celsius,
        BytesPerSecond,
        Megahertz,
        Rpm,
        Watt,
        Count
    };

    struct Axis
    {
        double min = 0.0;
        double max = 1.0;
        double step = 1.0;
        [[nodiscard]] int tickCount() const;
    };

    // round step for the axis: 1/2/2.5/5 x 10^n, or a binary multiple for byte rates
    [[nodiscard]] double niceStep(double range, int targetTicks, Unit unit);
    // expands [min, max] to whole steps; never produces more than a handful of grid lines
    [[nodiscard]] Axis computeAxis(double min, double max, Unit unit, int targetTicks = 4);
    [[nodiscard]] std::string formatValue(double value, Unit unit);
    [[nodiscard]] std::string formatAxisValue(double value, double step, Unit unit);
    [[nodiscard]] std::string formatRelativeTime(double secondsAgo);
}
