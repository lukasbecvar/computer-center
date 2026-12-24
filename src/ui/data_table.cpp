#include "ui/data_table.hpp"
#include "ui/widgets.hpp"
#include <algorithm>
#include <cmath>

namespace computer_center::ui
{
    void dataTable(UiContext& ctx, const Rect& rect, const std::vector<TableColumn>& columns, const TableModel& model, TableState& state)
    {
        if (rect.w < 40.0F || rect.h < kTableHeaderHeight)
        {
            return;
        }
        Renderer& r = ctx.r;
        const Theme& t = ctx.theme;
        const float contentH = static_cast<float>(model.rows) * kTableRowHeight;
        const Rect body{rect.x, rect.y + kTableHeaderHeight, rect.w, rect.h - kTableHeaderHeight};
        const float tableW = rect.w - (contentH > body.h + 0.5F ? 14.0F : 0.0F);

        // column layout
        constexpr float kPad = 10.0F;
        float fixed = 0.0F;
        float weight = 0.0F;
        for (const auto& column : columns)
        {
            if (rect.w >= column.hideBelow)
            {
                fixed += column.width;
                weight += column.weight;
            }
        }
        const float extra = std::max(0.0F, tableW - fixed);
        std::vector<Rect> cells(columns.size());
        float x = rect.x;
        for (std::size_t i = 0; i < columns.size(); ++i)
        {
            if (rect.w < columns[i].hideBelow)
            {
                continue;
            }
            const float w = columns[i].width + (weight > 0.0F ? extra * columns[i].weight / weight : 0.0F);
            cells[i] = Rect{x, rect.y, w, kTableHeaderHeight};
            x += w;
        }

        ctx.pushClip(rect);
        for (std::size_t i = 0; i < columns.size(); ++i)
        {
            const Rect& cell = cells[i];
            if (cell.w <= 0.0F)
            {
                continue;
            }
            const auto& column = columns[i];
            const bool active = column.sortable && state.sortColumn == static_cast<int>(i);
            const bool hover = column.sortable && ctx.hovered(cell);
            const std::string title = column.title + (active ? (state.descending ? " \xE2\x86\x93" : " \xE2\x86\x91") : "");
            const float y = cell.y + (cell.h - r.textHeight(11.0F)) / 2.0F;
            const Color color = active || hover ? t.text : t.textFaint;
            if (column.right)
            {
                drawTextRight(r, cell.right() - kPad, y, title, color, 11.0F);
            }
            else
            {
                r.drawText(title, cell.x + kPad, y, color, 11.0F);
            }
            if (column.sortable)
            {
                ctx.addHit(cell, [&state, i, first = column.descendingFirst](const MouseClick&)
                {
                    const int index = static_cast<int>(i);
                    state.descending = state.sortColumn == index ? !state.descending : first;
                    state.sortColumn = index;
                    state.scroll.offset = 0.0F;
                });
            }
        }
        r.fillRect(Rect{rect.x, body.y - 1.0F, rect.w, 1.0F}, t.borderSoft);
        ctx.popClip();

        if (model.rows == 0)
        {
            drawMessage(r, body, model.emptyText, {}, t);
            return;
        }

        ctx.beginScroll(body, contentH, state.scroll);
        const auto first = static_cast<std::size_t>(state.scroll.offset / kTableRowHeight);
        for (std::size_t row = first; row < model.rows; ++row)
        {
            const float y = body.y + static_cast<float>(row) * kTableRowHeight - state.scroll.offset;
            if (y >= body.bottom())
            {
                break;
            }
            const Rect line{rect.x, y, tableW, kTableRowHeight};
            const bool selected = model.id && state.selected >= 0 && model.id(row) == state.selected;
            const bool hover = model.onClick && ctx.hovered(line);
            if (selected)
            {
                r.fillRoundRect(line, 6.0F, withAlpha(t.accent, 34));
            }
            else if (hover)
            {
                r.fillRoundRect(line, 6.0F, t.panelAlt);
            }
            const float textY = y + (kTableRowHeight - r.textHeight(12.0F)) / 2.0F;
            for (std::size_t i = 0; i < columns.size(); ++i)
            {
                const Rect& cell = cells[i];
                if (cell.w <= 0.0F)
                {
                    continue;
                }
                const TableCell value = model.cell(row, static_cast<int>(i));
                const float available = cell.w - 2.0F * kPad;
                if (value.bar >= 0.0)
                {
                    const float w = static_cast<float>(std::clamp(value.bar, 0.0, 1.0)) * (cell.w - 8.0F);
                    r.fillRoundRect(Rect{cell.right() - 4.0F - w, y + 5.0F, w, kTableRowHeight - 10.0F}, 4.0F, withAlpha(value.color.value_or(t.accent), 40));
                }
                const std::string text = value.path ? fitPath(r, value.text, available, 12.0F) : fitText(r, value.text, available, 12.0F);
                const Color color = value.bar >= 0.0 ? t.text : value.color.value_or(t.text);
                if (columns[i].right)
                {
                    drawTextRight(r, cell.right() - kPad, textY, text, color, 12.0F);
                }
                else
                {
                    r.drawText(text, cell.x + kPad, textY, color, 12.0F);
                }
                if (text != value.text && ctx.hovered(Rect{cell.x, y, cell.w, kTableRowHeight}))
                {
                    ctx.setTooltip(fitText(r, value.text, 900.0F, 12.0F));
                }
            }
            if (model.onClick)
            {
                ctx.addHit(line, [action = model.onClick, row](const MouseClick& event) { action(row, event.clicks); });
            }
        }
        ctx.endScroll();
    }
}
