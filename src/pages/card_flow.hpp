#pragma once

#include "ui/icons.hpp"
#include "ui/widgets.hpp"
#include <functional>
#include <string>
#include <vector>

namespace computer_center::pages
{
    // a small label above its value
    struct Fact
    {
        std::string label;
        std::string value;
        ui::Color color;
        bool wide = false; // takes the whole row
    };

    // a labelled bar for something that has a natural maximum
    struct Meter
    {
        std::string label;
        std::string value;
        double fraction = 0.0;
        ui::Color color;
    };

    // one card of a page, see cardFlow; every part except the title is optional and drawn in this order
    struct FlowCard
    {
        ui::Icon icon = ui::Icon::Computer;
        ui::Color color;
        std::string title; // what it is, e.g. the model
        std::string subtitle; // which part of the computer
        bool wide = false; // always takes the whole width
        bool hero = false; // the large introduction of a page
        std::vector<Fact> tiles; // the most important numbers
        std::vector<Meter> meters;
        std::vector<Fact> facts;
        std::vector<std::string> chips;
        float height = 0.0F; // of the custom content
        std::function<void(ui::UiContext&, const ui::Rect&)> draw;
        std::string action; // button in the corner
        std::function<void()> onAction;
        bool actionEnabled = true;
    };

    // cards in rows without holes: two neighbours always end at the same height, those that differ too much take the whole width
    void cardFlow(ui::UiContext& ctx, const ui::Rect& rect, const std::vector<FlowCard>& cards, ui::ScrollState& scroll);
}
