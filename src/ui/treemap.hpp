#pragma once

#include "ui/geometry.hpp"
#include <vector>

namespace computer_center::ui
{
    // squarified treemap, weights sorted from the largest, zero weights get empty rectangles
    [[nodiscard]] std::vector<Rect> layoutTreemap(const Rect& area, const std::vector<double>& weights);
}
