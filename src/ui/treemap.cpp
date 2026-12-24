#include "ui/treemap.hpp"
#include <algorithm>
#include <limits>
#include <numeric>

namespace computer_center::ui
{
    std::vector<Rect> layoutTreemap(const Rect& area, const std::vector<double>& weights)
    {
        std::vector<Rect> result(weights.size());
        const double total = std::accumulate(weights.begin(), weights.end(), 0.0);
        if (total <= 0.0 || area.empty())
        {
            return result;
        }
        const double scale = static_cast<double>(area.w) * static_cast<double>(area.h) / total;
        double x = area.x;
        double y = area.y;
        double w = area.w;
        double h = area.h;
        std::size_t begin = 0;
        while (begin < weights.size() && weights[begin] > 0.0 && w > 0.0 && h > 0.0)
        {
            const double side = std::min(w, h);
            // extend the row while the worst aspect ratio keeps improving
            double sum = 0.0;
            double worst = std::numeric_limits<double>::max();
            std::size_t end = begin;
            const double largest = weights[begin] * scale;
            while (end < weights.size() && weights[end] > 0.0)
            {
                const double value = weights[end] * scale;
                const double candidate = sum + value;
                const double ratio = std::max(side * side * largest / (candidate * candidate), candidate * candidate / (side * side * value));
                if (ratio > worst)
                {
                    break;
                }
                worst = ratio;
                sum = candidate;
                ++end;
            }
            const double thickness = std::min(sum / side, std::max(w, h));
            double offset = 0.0;
            for (std::size_t i = begin; i < end; ++i)
            {
                const double length = weights[i] * scale / sum * side;
                result[i] = w >= h ? Rect{static_cast<float>(x), static_cast<float>(y + offset), static_cast<float>(thickness), static_cast<float>(length)}
                    : Rect{static_cast<float>(x + offset), static_cast<float>(y), static_cast<float>(length), static_cast<float>(thickness)};
                offset += length;
            }
            if (w >= h)
            {
                x += thickness;
                w -= thickness;
            }
            else
            {
                y += thickness;
                h -= thickness;
            }
            begin = end;
        }
        return result;
    }
}
