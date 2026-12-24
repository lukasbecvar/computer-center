#include "pages/card_flow.hpp"
#include <algorithm>
#include <array>

namespace computer_center::pages
{
    void cardFlow(ui::UiContext& ctx, const ui::Rect& rect, const std::vector<FlowCard>& cards, ui::ScrollState& scroll)
    {
        constexpr float kGap = 14.0F;
        const bool twoColumns = rect.w >= 680.0F;
        // positions first: the content height is needed before drawing
        std::vector<ui::Rect> places(cards.size()); // x and w as 0/1 column flags for now
        std::array<float, 2> bottom{0.0F, 0.0F};
        for (std::size_t i = 0; i < cards.size(); ++i)
        {
            const auto& card = cards[i];
            const float h = card.draw ? card.height + 46.0F : ui::keyValueCardHeight(card.rows.size());
            if (card.wide || !twoColumns)
            {
                const float y = std::max(bottom[0], bottom[1]);
                places[i] = ui::Rect{0.0F, y, 2.0F, h};
                bottom.fill(y + h + kGap);
            }
            else
            {
                const std::size_t column = bottom[0] <= bottom[1] ? 0 : 1;
                places[i] = ui::Rect{static_cast<float>(column), bottom[column], 1.0F, h};
                bottom[column] += h + kGap;
            }
        }
        const float width = ctx.beginScroll(rect, std::max(bottom[0], bottom[1]) - kGap, scroll);
        const float columnW = (width - kGap) / 2.0F;
        for (std::size_t i = 0; i < cards.size(); ++i)
        {
            const auto& place = places[i];
            const ui::Rect area{rect.x + place.x * (columnW + kGap), rect.y + place.y - scroll.offset, place.w > 1.5F ? width : columnW, place.h};
            if (area.intersect(rect).empty())
            {
                continue;
            }
            if (cards[i].draw)
            {
                ui::drawPanel(ctx.r, area, ctx.theme);
                ctx.r.drawText(cards[i].title, area.x + 18.0F, area.y + 15.0F, ctx.theme.text, 13.0F);
                ctx.pushClip(area);
                cards[i].draw(ctx, ui::Rect{area.x + 18.0F, area.y + 40.0F, area.w - 36.0F, area.h - 46.0F});
                ctx.popClip();
            }
            else
            {
                ui::keyValueCard(ctx, area, cards[i].title, cards[i].rows);
            }
        }
        ctx.endScroll();
    }
}
