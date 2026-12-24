#include "pages/disks/tab.hpp"
#include "ui/components.hpp"
#include "ui/data_table.hpp"
#include "utils/format.hpp"
#include <algorithm>
#include <array>
#include <ctime>
#include <numeric>

namespace computer_center::pages
{
    namespace
    {
        constexpr float kGap = 14.0F;

        constexpr std::array<ui::Color, storage::kFileCategoryCount> kCategoryColors = {{
            {99, 152, 255, 255}, {52, 211, 153, 255}, {167, 139, 250, 255}, {251, 191, 36, 255}, {244, 114, 182, 255},
            {56, 189, 248, 255}, {248, 113, 113, 255}, {163, 190, 90, 255}, {45, 180, 170, 255}, {100, 108, 122, 255},
        }};

        ui::Color colorOf(storage::FileCategory category)
        {
            return kCategoryColors[static_cast<std::size_t>(category)];
        }

        std::string formatDate(std::int64_t seconds)
        {
            const auto time = static_cast<std::time_t>(seconds);
            std::tm local{};
            char text[32];
            return ::localtime_r(&time, &local) != nullptr && std::strftime(text, sizeof(text), "%Y-%m-%d %H:%M", &local) > 0 ? text : "N/A";
        }

        class LargeFilesTab final : public DiskTab
        {
            public:
                LargeFilesTab(Services& services, ScanView& scan): DiskTab(services), m_scan(scan) { m_table.sortColumn = 1; }
                bool onEvent(const SDL_Event& event) override { return m_scan.onEvent(event); }
                void onHide() override { m_scan.blur(); }

                void render(ui::UiContext& ctx, const ui::Rect& rect) override
                {
                    const auto body = m_scan.render(ctx, rect);
                    if (!body.has_value())
                    {
                        return;
                    }
                    const auto& t = ctx.theme;
                    const auto result = m_scan.result();
                    sort(result);
                    const bool selected = m_table.selected >= 0 && static_cast<std::size_t>(m_table.selected) < result->largest.size();
                    ui::drawPanel(ctx.r, *body, t);
                    ctx.r.drawText("Largest files", body->x + 18.0F, body->y + 16.0F, t.text, 13.0F);
                    ctx.r.drawText(ui::fitText(ctx.r, "The " + std::to_string(storage::kLargestFilesLimit) + " biggest ones at most. Double-click opens the folder.", body->w - 300.0F, 12.0F), body->x + 118.0F, body->y + 17.0F, t.textFaint, 12.0F);
                    ui::button(ctx, ui::Rect{body->right() - 12.0F - 148.0F, body->y + 9.0F, 148.0F, 28.0F}, "Open in file manager", ui::ButtonKind::Secondary, [this, result]
                    {
                        m_services.showInFileManager(result->largest[static_cast<std::size_t>(m_table.selected)].path);
                    }, 12.0F, selected);

                    const std::vector<ui::TableColumn> columns = {
                        {"Path", 200.0F, 1.0F, false, true, false},
                        {"Size", 100.0F, 0.0F, true, true, true},
                        {"Modified", 138.0F, 0.0F, true, true, true, 480.0F},
                    };
                    ui::TableModel model;
                    model.rows = m_rows.size();
                    model.emptyText = "No files found";
                    model.id = [this](std::size_t row) { return static_cast<std::int64_t>(m_rows[row]); };
                    model.onClick = [this, result](std::size_t row, int clicks)
                    {
                        m_table.selected = static_cast<std::int64_t>(m_rows[row]);
                        if (clicks >= 2)
                        {
                            m_services.showInFileManager(result->largest[m_rows[row]].path);
                        }
                    };
                    const double largest = result->largest.empty() ? 1.0 : static_cast<double>(result->largest.front().bytes);
                    model.cell = [this, &t, result, largest](std::size_t row, int column) -> ui::TableCell
                    {
                        const auto& file = result->largest[m_rows[row]];
                        switch (column)
                        {
                            case 0: return {file.path, t.text, -1.0, true};
                            case 1: return {utils::formatBytes(file.bytes), colorOf(storage::categoryForExtension(storage::fileExtension(file.path.substr(file.path.rfind('/') + 1)))), static_cast<double>(file.bytes) / largest};
                            default: return {formatDate(file.modified), t.textDim};
                        }
                    };
                    ui::dataTable(ctx, ui::Rect{body->x + 8.0F, body->y + 44.0F, body->w - 16.0F, body->h - 52.0F}, columns, model, m_table);
                }

            private:
                void sort(const std::shared_ptr<const storage::ScanResult>& result)
                {
                    if (result == m_sorted && m_table.sortColumn == m_sortedColumn && m_table.descending == m_sortedDescending)
                    {
                        return;
                    }
                    if (result != m_sorted)
                    {
                        m_table.selected = -1;
                        m_table.scroll = {};
                    }
                    m_sorted = result;
                    m_sortedColumn = m_table.sortColumn;
                    m_sortedDescending = m_table.descending;
                    m_rows.resize(result->largest.size());
                    std::iota(m_rows.begin(), m_rows.end(), 0U);
                    std::stable_sort(m_rows.begin(), m_rows.end(), [&](std::size_t a, std::size_t b)
                    {
                        const auto& x = result->largest[m_sortedDescending ? b : a];
                        const auto& y = result->largest[m_sortedDescending ? a : b];
                        return m_sortedColumn == 0 ? x.path < y.path : (m_sortedColumn == 1 ? x.bytes < y.bytes : x.modified < y.modified);
                    });
                }

                ScanView& m_scan;
                ui::TableState m_table;
                std::shared_ptr<const storage::ScanResult> m_sorted;
                std::vector<std::size_t> m_rows;
                int m_sortedColumn = -1;
                bool m_sortedDescending = true;
        };

        class FileTypesTab final : public DiskTab
        {
            public:
                FileTypesTab(Services& services, ScanView& scan): DiskTab(services), m_scan(scan) { m_table.sortColumn = 2; }
                bool onEvent(const SDL_Event& event) override { return m_scan.onEvent(event); }
                void onHide() override { m_scan.blur(); }

                void render(ui::UiContext& ctx, const ui::Rect& rect) override
                {
                    const auto body = m_scan.render(ctx, rect);
                    if (!body.has_value())
                    {
                        return;
                    }
                    const auto& t = ctx.theme;
                    const auto result = m_scan.result();
                    if (result != m_sorted)
                    {
                        m_category = -1;
                    }
                    const std::uint64_t total = std::accumulate(result->categoryBytes.begin(), result->categoryBytes.end(), std::uint64_t{0});

                    std::vector<int> order(storage::kFileCategoryCount);
                    std::iota(order.begin(), order.end(), 0);
                    std::stable_sort(order.begin(), order.end(), [&result](int a, int b) { return result->categoryBytes[static_cast<std::size_t>(a)] > result->categoryBytes[static_cast<std::size_t>(b)]; });
                    std::vector<ui::StackSegment> segments;
                    for (const int index : order)
                    {
                        const auto category = static_cast<storage::FileCategory>(index);
                        const auto bytes = result->categoryBytes[static_cast<std::size_t>(index)];
                        segments.push_back({storage::categoryName(category), static_cast<double>(bytes), colorOf(category), utils::formatBytes(bytes)});
                    }

                    const bool wide = body->w >= 640.0F;
                    const float listW = wide ? 280.0F : body->w;
                    const float listH = wide ? body->h : std::min(320.0F, body->h * 0.5F);
                    const ui::Rect categories{body->x, body->y, listW, listH};
                    ui::drawPanel(ctx.r, categories, t);
                    ctx.r.drawText("Categories", categories.x + 18.0F, categories.y + 15.0F, t.text, 13.0F);
                    ui::stackedBar(ctx, ui::Rect{categories.x + 18.0F, categories.y + 42.0F, categories.w - 36.0F, 14.0F}, segments, static_cast<double>(total));
                    const ui::Rect rows{categories.x + 8.0F, categories.y + 66.0F, categories.w - 16.0F, categories.h - 74.0F};
                    constexpr float kRow = 36.0F;
                    const float width = ctx.beginScroll(rows, static_cast<float>(order.size() + 1) * kRow, m_scroll);
                    float y = rows.y - m_scroll.offset;
                    const auto entry = [&](int index, const std::string& name, const ui::Color& color, std::uint64_t bytes, std::uint64_t files)
                    {
                        const ui::Rect row{rows.x, y, width, kRow};
                        if (m_category == index || ctx.hovered(row))
                        {
                            ctx.r.fillRoundRect(row, 6.0F, m_category == index ? ui::withAlpha(t.accent, 34) : t.panelAlt);
                        }
                        ctx.r.fillRoundRect(ui::Rect{row.x + 10.0F, y + 13.0F, 10.0F, 10.0F}, 3.0F, color);
                        ctx.r.drawText(name, row.x + 30.0F, y + 4.0F, t.text, 12.0F);
                        ctx.r.drawText(utils::formatCount(static_cast<double>(files)) + (files == 1 ? " file" : " files"), row.x + 30.0F, y + 19.0F, t.textFaint, 11.0F);
                        ui::drawTextRight(ctx.r, row.right() - 10.0F, y + 4.0F, utils::formatBytes(bytes), t.text, 12.0F);
                        ui::drawTextRight(ctx.r, row.right() - 10.0F, y + 19.0F, total > 0 ? utils::formatPercent(static_cast<double>(bytes) / static_cast<double>(total) * 100.0) : "0.0%", t.textFaint, 11.0F);
                        ctx.addHit(row, [this, index](const ui::MouseClick&)
                        {
                            m_category = index;
                            m_table.scroll = {};
                        });
                        y += kRow;
                    };
                    entry(-1, "All types", t.textDim, total, std::accumulate(result->categoryFiles.begin(), result->categoryFiles.end(), std::uint64_t{0}));
                    for (const int index : order)
                    {
                        const auto i = static_cast<std::size_t>(index);
                        entry(index, storage::categoryName(static_cast<storage::FileCategory>(index)), kCategoryColors[i], result->categoryBytes[i], result->categoryFiles[i]);
                    }
                    ctx.endScroll();

                    const ui::Rect extensions = wide ? ui::Rect{body->x + listW + kGap, body->y, body->w - listW - kGap, body->h} : ui::Rect{body->x, body->y + listH + kGap, body->w, body->h - listH - kGap};
                    renderExtensions(ctx, extensions, result);
                }

            private:
                void renderExtensions(ui::UiContext& ctx, const ui::Rect& rect, const std::shared_ptr<const storage::ScanResult>& result)
                {
                    const auto& t = ctx.theme;
                    if (result != m_sorted || m_table.sortColumn != m_sortedColumn || m_table.descending != m_sortedDescending || m_category != m_sortedCategory)
                    {
                        m_sorted = result;
                        m_sortedColumn = m_table.sortColumn;
                        m_sortedDescending = m_table.descending;
                        m_sortedCategory = m_category;
                        m_rows.clear();
                        for (std::size_t i = 0; i < result->extensions.size(); ++i)
                        {
                            if (m_category < 0 || static_cast<int>(result->extensions[i].category) == m_category)
                            {
                                m_rows.push_back(i);
                            }
                        }
                        std::stable_sort(m_rows.begin(), m_rows.end(), [&](std::size_t a, std::size_t b)
                        {
                            const auto& x = result->extensions[m_sortedDescending ? b : a];
                            const auto& y = result->extensions[m_sortedDescending ? a : b];
                            switch (m_sortedColumn)
                            {
                                case 0: return x.extension < y.extension;
                                case 1: return x.category < y.category;
                                case 3: return x.files < y.files;
                                default: return x.bytes < y.bytes;
                            }
                        });
                    }
                    ui::drawPanel(ctx.r, rect, t);
                    ctx.r.drawText("Extensions", rect.x + 18.0F, rect.y + 15.0F, t.text, 13.0F);
                    ctx.r.drawText(std::to_string(m_rows.size()), rect.x + 106.0F, rect.y + 16.0F, t.textFaint, 12.0F);
                    double largest = 1.0;
                    for (const auto row : m_rows)
                    {
                        largest = std::max(largest, static_cast<double>(result->extensions[row].bytes));
                    }
                    const std::vector<ui::TableColumn> columns = {
                        {"Extension", 110.0F, 1.0F, false, true, false},
                        {"Category", 100.0F, 0.6F, false, true, false, 420.0F},
                        {"Size", 110.0F, 0.6F, true, true, true},
                        {"Files", 80.0F, 0.2F, true, true, true},
                    };
                    ui::TableModel model;
                    model.rows = m_rows.size();
                    model.emptyText = "No files of this kind";
                    model.cell = [this, &t, result, largest](std::size_t row, int column) -> ui::TableCell
                    {
                        const auto& item = result->extensions[m_rows[row]];
                        switch (column)
                        {
                            case 0: return {item.extension.empty() ? "(none)" : "." + item.extension, item.extension.empty() ? t.textDim : t.text};
                            case 1: return {storage::categoryName(item.category), colorOf(item.category)};
                            case 2: return {utils::formatBytes(item.bytes), colorOf(item.category), static_cast<double>(item.bytes) / largest};
                            default: return {utils::formatCount(static_cast<double>(item.files)), t.textDim};
                        }
                    };
                    ui::dataTable(ctx, ui::Rect{rect.x + 8.0F, rect.y + 40.0F, rect.w - 16.0F, rect.h - 48.0F}, columns, model, m_table);
                }

                ScanView& m_scan;
                ui::TableState m_table;
                ui::ScrollState m_scroll;
                int m_category = -1; // selected filter, -1 = all
                std::shared_ptr<const storage::ScanResult> m_sorted;
                std::vector<std::size_t> m_rows;
                int m_sortedColumn = -1;
                bool m_sortedDescending = true;
                int m_sortedCategory = -2;
        };
    }

    std::unique_ptr<DiskTab> makeLargeFilesTab(Services& services, ScanView& scan)
    {
        return std::make_unique<LargeFilesTab>(services, scan);
    }

    std::unique_ptr<DiskTab> makeFileTypesTab(Services& services, ScanView& scan)
    {
        return std::make_unique<FileTypesTab>(services, scan);
    }
}
