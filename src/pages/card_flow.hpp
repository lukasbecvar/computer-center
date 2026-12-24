#pragma once

#include "ui/widgets.hpp"
#include <functional>
#include <string>
#include <vector>

namespace computer_center::pages
{
    // cards of different heights in one or two columns, inside a scrolled page
    struct FlowCard
    {
        std::string title;
        std::vector<ui::KeyValue> rows;
        bool wide = false; // spans both columns
        float height = 0.0F; // of the custom content, used when draw is set
        std::function<void(ui::UiContext&, const ui::Rect&)> draw = nullptr; // instead of the rows
    };
    void cardFlow(ui::UiContext& ctx, const ui::Rect& rect, const std::vector<FlowCard>& cards, ui::ScrollState& scroll);
}
