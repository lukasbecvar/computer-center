#pragma once

#include "ui/context.hpp"
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace computer_center::ui
{
    struct TableColumn
    {
        std::string title;
        float width = 80.0F; // minimum width
        float weight = 0.0F; // share of the remaining space
        bool right = false; // right aligned
        bool sortable = true;
        bool descendingFirst = false; // direction of the first click
        float hideBelow = 0.0F; // dropped when the table is narrower
    };

    struct TableCell
    {
        std::string text;
        std::optional<Color> color = std::nullopt;
        double bar = -1.0; // 0..1 draws a bar behind the text
        bool path = false; // shorten in the middle instead of at the end
    };

    struct TableState
    {
        int sortColumn = 0;
        bool descending = true;
        std::int64_t selected = -1;
        ScrollState scroll;
    };

    struct TableModel
    {
        std::size_t rows = 0;
        std::function<TableCell(std::size_t row, int column)> cell;
        std::function<std::int64_t(std::size_t row)> id;
        std::function<void(std::size_t row, int clicks)> onClick;
        std::string emptyText = "Nothing to show";
    };

    inline constexpr float kTableHeaderHeight = 30.0F;
    inline constexpr float kTableRowHeight = 28.0F;

    // asks only for visible rows, the header merely changes sortColumn and descending, sorting is up to the owner of the data
    void dataTable(UiContext& ctx, const Rect& rect, const std::vector<TableColumn>& columns, const TableModel& model, TableState& state);
}
