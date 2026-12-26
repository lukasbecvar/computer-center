#include "ui/units.hpp"
#include "utils/format.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>

namespace computer_center::ui
{
    namespace
    {
        constexpr int kMaxTicks = 12;

        std::string number(const char* format, double value)
        {
            char buffer[64];
            // the formats come from this file only
            #pragma GCC diagnostic push
            #pragma GCC diagnostic ignored "-Wformat-nonliteral"
            std::snprintf(buffer, sizeof(buffer), format, value);
            #pragma GCC diagnostic pop
            return buffer;
        }
    }

    int Axis::tickCount() const
    {
        return static_cast<int>(std::lround((max - min) / step)) + 1;
    }

    double niceStep(double range, int targetTicks, Unit unit)
    {
        const double raw = std::max(range, 1e-9) / std::max(1, targetTicks);
        if (!std::isfinite(raw))
        {
            return 1.0;
        }
        if (unit == Unit::BytesPerSecond)
        {
            double base = 1.0;
            while (raw > base * 512.0)
            {
                base *= 1024.0;
            }
            for (const double factor : {1.0, 2.0, 5.0, 10.0, 20.0, 50.0, 100.0, 200.0, 256.0, 512.0})
            {
                if (factor * base >= raw)
                {
                    return factor * base;
                }
            }
            return base * 1024.0;
        }
        const double base = std::pow(10.0, std::floor(std::log10(raw)));
        for (const double factor : {1.0, 2.0, 2.5, 5.0})
        {
            if (factor * base >= raw * (1.0 - 1e-9))
            {
                return factor * base;
            }
        }
        return base * 10.0;
    }

    Axis computeAxis(double min, double max, Unit unit, int targetTicks)
    {
        if (!std::isfinite(min) || !std::isfinite(max))
        {
            min = 0.0;
            max = 1.0;
        }
        if (max <= min)
        {
            max = min + 1.0;
        }
        Axis axis;
        axis.step = niceStep(max - min, targetTicks, unit);
        axis.min = std::floor(min / axis.step + 1e-9) * axis.step;
        axis.max = std::ceil(max / axis.step - 1e-9) * axis.step;
        // a hard limit, so that no input can ever flood the chart with grid lines
        while (axis.tickCount() > kMaxTicks)
        {
            axis.step *= 2.0;
            axis.min = std::floor(min / axis.step) * axis.step;
            axis.max = std::ceil(max / axis.step) * axis.step;
        }
        return axis;
    }

    std::string formatValue(double value, Unit unit)
    {
        switch (unit)
        {
            case Unit::Percent: return number("%.1f%%", value);
            case Unit::Celsius: return number("%.1f \xC2\xB0""C", value);
            case Unit::BytesPerSecond: return utils::formatRate(value);
            case Unit::Megahertz: return value >= 1000.0 ? number("%.2f GHz", value / 1000.0) : number("%.0f MHz", value);
            case Unit::Rpm: return number("%.0f RPM", value);
            case Unit::Watt: return number(value < 10.0 ? "%.1f W" : "%.0f W", value);
            case Unit::Count: return value >= 10000.0 ? utils::formatCount(value) : number("%.0f", value);
        }
        return {};
    }

    std::string formatAxisValue(double value, double step, Unit unit)
    {
        const bool whole = std::fabs(step - std::round(step)) < 1e-9;
        switch (unit)
        {
            case Unit::Percent: return number(whole ? "%.0f%%" : "%.1f%%", value);
            case Unit::Celsius: return number(whole ? "%.0f\xC2\xB0" : "%.1f\xC2\xB0", value);
            case Unit::BytesPerSecond:
            {
                if (value <= 0.0)
                {
                    return "0";
                }
                constexpr const char* units[] = {" B/s", " KiB/s", " MiB/s", " GiB/s", " TiB/s", " PiB/s"};
                std::size_t index = 0;
                while (index + 1 < std::size(units) && value >= 1024.0)
                {
                    value /= 1024.0;
                    ++index;
                }
                return number(std::fabs(value - std::round(value)) < 0.05 ? "%.0f" : "%.1f", value) + units[index];
            }
            case Unit::Megahertz: return number("%.1f GHz", value / 1000.0);
            case Unit::Rpm: return number("%.0f", value);
            case Unit::Watt: return number(whole ? "%.0f W" : "%.1f W", value);
            case Unit::Count: return value >= 1000.0 ? utils::formatCount(value) : number(whole ? "%.0f" : "%.1f", value);
        }
        return {};
    }

    std::string formatRelativeTime(double secondsAgo)
    {
        char buffer[48];
        const long s = std::lround(std::max(0.0, secondsAgo));
        if (s < 1)
        {
            return "now";
        }
        if (s < 60)
        {
            std::snprintf(buffer, sizeof(buffer), "-%lds", s);
        }
        else if (s < 3600)
        {
            if (s < 600 && s % 60 != 0)
            {
                std::snprintf(buffer, sizeof(buffer), "-%ldm %02lds", s / 60, s % 60);
            }
            else
            {
                std::snprintf(buffer, sizeof(buffer), "-%ldm", s / 60);
            }
        }
        else if (s < 86400)
        {
            std::snprintf(buffer, sizeof(buffer), "-%ldh %02ldm", s / 3600, (s % 3600) / 60);
        }
        else
        {
            std::snprintf(buffer, sizeof(buffer), "-%ldd %ldh", s / 86400, (s % 86400) / 3600);
        }
        return buffer;
    }
}
