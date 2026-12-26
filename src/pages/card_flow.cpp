#include "pages/card_flow.hpp"
#include <algorithm>
#include <cmath>

namespace computer_center::pages
{
    namespace
    {
        constexpr float kGap = 14.0F;
        constexpr float kPadding = 18.0F;
        constexpr float kTileHeight = 60.0F;
        constexpr float kTileGap = 10.0F;
        constexpr float kMeterHeight = 36.0F;
        constexpr float kFactHeight = 42.0F;
        constexpr float kFactStretch = 20.0F; // how much a row of facts may grow to match the neighbour
        constexpr float kChipHeight = 22.0F;
        constexpr float kChipStep = 28.0F;
        constexpr float kChipText = 11.0F;

        float headerHeight(const FlowCard& card)
        {
            return card.hero ? 88.0F : 68.0F;
        }

        std::size_t columnsFor(float width, float smallest, float gap, std::size_t most)
        {
            return std::clamp<std::size_t>(static_cast<std::size_t>((width + gap) / (smallest + gap)), 1, std::max<std::size_t>(1, most));
        }

        struct Cell
        {
            std::size_t row;
            std::size_t column;
        };

        // wide facts start a new row and fill it
        std::vector<Cell> placeFacts(const std::vector<Fact>& facts, std::size_t columns, std::size_t& rows)
        {
            std::vector<Cell> cells;
            std::size_t row = 0;
            std::size_t column = 0;
            for (const auto& fact : facts)
            {
                if ((fact.wide && column > 0) || column >= columns)
                {
                    ++row;
                    column = 0;
                }
                cells.push_back({row, column});
                column = fact.wide ? columns : column + 1;
            }
            rows = facts.empty() ? 0 : row + 1;
            return cells;
        }

        std::vector<ui::Rect> placeChips(const ui::Renderer& r, const std::vector<std::string>& chips, float width)
        {
            std::vector<ui::Rect> places;
            float x = 0.0F;
            float y = 0.0F;
            for (const auto& chip : chips)
            {
                const float w = std::min(width, r.textWidth(chip, kChipText) + 20.0F);
                if (x > 0.0F && x + w > width)
                {
                    x = 0.0F;
                    y += kChipStep;
                }
                places.push_back(ui::Rect{x, y, w, kChipHeight});
                x += w + 6.0F;
            }
            return places;
        }

        std::size_t factColumns(const FlowCard& card, float width)
        {
            // a few facts fit in one line, more of them read better in a regular grid
            return columnsFor(width, 150.0F, 16.0F, card.facts.size() == 5 ? 5 : 4);
        }

        std::size_t factRows(const FlowCard& card, float cardWidth)
        {
            std::size_t rows = 0;
            (void)placeFacts(card.facts, factColumns(card, cardWidth - 2.0F * kPadding), rows);
            return rows;
        }

        // draws the card, or only measures it when ctx is null; stretch is added to every row of facts
        float layoutCard(const ui::Renderer& r, ui::UiContext* ctx, const FlowCard& card, const ui::Rect& area, float stretch = 0.0F)
        {
            const float x = area.x + kPadding;
            const float width = area.w - 2.0F * kPadding;
            float y = area.y + headerHeight(card);
            if (!card.tiles.empty())
            {
                std::size_t columns = columnsFor(width, 150.0F, kTileGap, card.tiles.size());
                // no single tile alone in the last row
                columns -= columns > 2 && card.tiles.size() % columns == 1 ? 1 : 0;
                const float w = (width - kTileGap * static_cast<float>(columns - 1)) / static_cast<float>(columns);
                for (std::size_t i = 0; ctx != nullptr && i < card.tiles.size(); ++i)
                {
                    const auto& tile = card.tiles[i];
                    const ui::Rect place{x + static_cast<float>(i % columns) * (w + kTileGap), y + static_cast<float>(i / columns) * (kTileHeight + kTileGap), w, kTileHeight};
                    ctx->r.fillRoundRect(place, ctx->theme.radiusSmall, ui::withAlpha(ctx->theme.inset, 190));
                    ctx->r.drawText(ui::fitText(r, tile.label, w - 24.0F, 11.0F), place.x + 12.0F, place.y + 10.0F, ctx->theme.textDim, 11.0F);
                    const std::string value = ui::fitText(r, tile.value, w - 24.0F, 15.0F);
                    ctx->r.drawText(value, place.x + 12.0F, place.y + 29.0F, tile.color, 15.0F);
                    if (value != tile.value && ctx->hovered(place))
                    {
                        ctx->setTooltip(tile.value);
                    }
                }
                const std::size_t rows = (card.tiles.size() + columns - 1) / columns;
                y += static_cast<float>(rows) * (kTileHeight + kTileGap) + 4.0F;
            }
            if (!card.meters.empty())
            {
                const std::size_t columns = columnsFor(width, 300.0F, 24.0F, card.meters.size());
                const float w = (width - 24.0F * static_cast<float>(columns - 1)) / static_cast<float>(columns);
                for (std::size_t i = 0; ctx != nullptr && i < card.meters.size(); ++i)
                {
                    const auto& meter = card.meters[i];
                    const float left = x + static_cast<float>(i % columns) * (w + 24.0F);
                    const float top = y + static_cast<float>(i / columns) * kMeterHeight;
                    ctx->r.drawText(meter.label, left, top, ctx->theme.textDim, 12.0F);
                    ui::drawTextRight(ctx->r, left + w, top, ui::fitText(r, meter.value, w - r.textWidth(meter.label, 12.0F) - 12.0F, 12.0F), ctx->theme.text, 12.0F);
                    ui::drawBar(ctx->r, ui::Rect{left, top + 19.0F, w, 6.0F}, meter.fraction, meter.color, ctx->theme);
                }
                y += static_cast<float>((card.meters.size() + columns - 1) / columns) * kMeterHeight;
            }
            if (!card.facts.empty())
            {
                y += card.meters.empty() ? 0.0F : 4.0F;
                const std::size_t columns = factColumns(card, width);
                const float step = kFactHeight + stretch;
                const float w = (width - 16.0F * static_cast<float>(columns - 1)) / static_cast<float>(columns);
                std::size_t rows = 0;
                const auto cells = placeFacts(card.facts, columns, rows);
                for (std::size_t i = 0; ctx != nullptr && i < cells.size(); ++i)
                {
                    const auto& fact = card.facts[i];
                    const ui::Rect place{x + static_cast<float>(cells[i].column) * (w + 16.0F), y + static_cast<float>(cells[i].row) * step, fact.wide ? width : w, kFactHeight};
                    ctx->r.drawText(ui::fitText(r, fact.label, place.w, 11.0F), place.x, place.y, ctx->theme.textFaint, 11.0F);
                    const std::string value = ui::fitText(r, fact.value, place.w, 13.0F);
                    ctx->r.drawText(value, place.x, place.y + 16.0F, fact.color, 13.0F);
                    if (value != fact.value && ctx->hovered(place))
                    {
                        ctx->setTooltip(fact.value);
                    }
                }
                y += static_cast<float>(rows) * step;
            }
            if (!card.chips.empty())
            {
                y += 2.0F;
                const auto places = placeChips(r, card.chips, width);
                for (std::size_t i = 0; ctx != nullptr && i < places.size(); ++i)
                {
                    const ui::Rect place{x + places[i].x, y + places[i].y, places[i].w, places[i].h};
                    ctx->r.fillRoundRect(place, 6.0F, ctx->theme.panelAlt);
                    ui::drawTextCentered(ctx->r, place, ui::fitText(r, card.chips[i], place.w - 14.0F, kChipText), ctx->theme.textDim, kChipText);
                }
                y += places.back().y + kChipStep;
            }
            if (card.draw)
            {
                if (ctx != nullptr)
                {
                    card.draw(*ctx, ui::Rect{x, y, width, card.height});
                }
                y += card.height;
            }
            return y + 8.0F - area.y;
        }

        void drawCard(ui::UiContext& ctx, const FlowCard& card, const ui::Rect& area, float stretch)
        {
            ui::Renderer& r = ctx.r;
            const auto& t = ctx.theme;
            if (card.hero)
            {
                r.fillRoundRectGradient(area, t.radius, ui::mix(t.panel, card.color, 0.16F), t.panel);
                r.strokeRoundRect(area, t.radius, ui::mix(t.borderSoft, card.color, 0.2F));
            }
            else
            {
                ui::drawPanel(r, area, t);
            }
            float right = area.right() - kPadding;
            if (!card.action.empty())
            {
                const float w = r.textWidth(card.action, 12.0F) + 24.0F;
                ui::button(ctx, ui::Rect{right - w, area.y + 20.0F, w, 28.0F}, card.action, ui::ButtonKind::Secondary, card.onAction, 12.0F, card.actionEnabled);
                right -= w + 12.0F;
            }
            const float size = card.hero ? 52.0F : 38.0F;
            const ui::Rect tile{area.x + kPadding, area.y + (card.hero ? 18.0F : 15.0F), size, size};
            ui::drawIconTile(r, tile, card.icon, card.color);
            const float x = tile.right() + (card.hero ? 16.0F : 12.0F);
            const float titleSize = card.hero ? 20.0F : 15.0F;
            const std::string title = ui::fitText(r, card.title, right - x, titleSize);
            // the kind above the name, except in the introduction where the name comes first
            r.drawText(title, x, area.y + (card.hero ? 20.0F : 31.0F), t.text, titleSize);
            r.drawText(ui::fitText(r, card.subtitle, right - x, card.hero ? 13.0F : 11.0F), x, area.y + (card.hero ? 49.0F : 15.0F), t.textDim, card.hero ? 13.0F : 11.0F);
            if (title != card.title && ctx.hovered(ui::Rect{x, area.y, right - x, headerHeight(card)}))
            {
                ctx.setTooltip(card.title);
            }
            ctx.pushClip(area);
            (void)layoutCard(r, &ctx, card, area, stretch);
            ctx.popClip();
        }

        struct Place
        {
            ui::Rect area;
            float stretch = 0.0F;
        };

        // positions relative to the top; returns the height of everything
        float arrange(const ui::Renderer& r, const std::vector<FlowCard>& cards, float width, bool twoColumns, std::vector<Place>& places)
        {
            constexpr float kTolerance = 16.0F; // of empty space at the bottom of the shorter card
            const float half = (width - kGap) / 2.0F;
            float y = 0.0F;
            places.clear();
            for (std::size_t i = 0; i < cards.size();)
            {
                if (twoColumns && i + 1 < cards.size() && !cards[i].wide && !cards[i + 1].wide)
                {
                    const float left = layoutCard(r, nullptr, cards[i], ui::Rect{0.0F, 0.0F, half, 0.0F});
                    const float right = layoutCard(r, nullptr, cards[i + 1], ui::Rect{0.0F, 0.0F, half, 0.0F});
                    const float missing = std::abs(left - right);
                    const auto rows = static_cast<float>(factRows(cards[left < right ? i : i + 1], half));
                    if (missing <= rows * kFactStretch + kTolerance)
                    {
                        const float height = std::max(left, right);
                        const float stretch = rows > 0.0F ? std::min(kFactStretch, missing / rows) : 0.0F;
                        places.push_back({ui::Rect{0.0F, y, half, height}, left < right ? stretch : 0.0F});
                        places.push_back({ui::Rect{half + kGap, y, half, height}, left < right ? 0.0F : stretch});
                        y += height + kGap;
                        i += 2;
                        continue;
                    }
                }
                const float height = layoutCard(r, nullptr, cards[i], ui::Rect{0.0F, 0.0F, width, 0.0F});
                places.push_back({ui::Rect{0.0F, y, width, height}});
                y += height + kGap;
                ++i;
            }
            return std::max(0.0F, y - kGap);
        }
    }

    void cardFlow(ui::UiContext& ctx, const ui::Rect& rect, const std::vector<FlowCard>& cards, ui::ScrollState& scroll)
    {
        constexpr float kScrollbar = 14.0F; // taken by beginScroll when the content is too high
        const bool twoColumns = rect.w >= 680.0F;
        std::vector<Place> places;
        float height = arrange(ctx.r, cards, rect.w, twoColumns, places);
        if (height > rect.h)
        {
            height = arrange(ctx.r, cards, rect.w - kScrollbar, twoColumns, places);
        }
        (void)ctx.beginScroll(rect, height, scroll);
        for (std::size_t i = 0; i < cards.size(); ++i)
        {
            const ui::Rect area{rect.x + places[i].area.x, rect.y + places[i].area.y - scroll.offset, places[i].area.w, places[i].area.h};
            if (!area.intersect(rect).empty())
            {
                drawCard(ctx, cards[i], area, places[i].stretch);
            }
        }
        ctx.endScroll();
    }
}
