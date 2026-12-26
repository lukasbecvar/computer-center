#include "pages/disks/tab.hpp"
#include "ui/treemap.hpp"
#include "utils/format.hpp"
#include <algorithm>
#include <array>
#include <set>

namespace computer_center::pages
{
    namespace
    {
        constexpr float kGap = 14.0F;
        constexpr float kRow = 28.0F;
        constexpr std::size_t kMaxTiles = 160;
        constexpr std::size_t kMaxRows = 20000;

        constexpr std::array<ui::Color, 8> kPalette = {{
            {72, 118, 204, 255}, {46, 150, 118, 255}, {128, 104, 196, 255}, {176, 124, 48, 255},
            {58, 142, 168, 255}, {170, 84, 108, 255}, {104, 138, 66, 255}, {112, 122, 146, 255},
        }};

        class UsageTab final : public DiskTab
        {
            public:
                UsageTab(Services& services, ScanView& scan): DiskTab(services), m_scan(scan) {}
                bool onEvent(const SDL_Event& event) override
                {
                    if (m_scan.onEvent(event))
                    {
                        return true;
                    }
                    if (event.type == SDL_EVENT_KEY_DOWN && (event.key.key == SDLK_BACKSPACE || event.key.key == SDLK_ESCAPE) && m_result != nullptr && m_current != 0)
                    {
                        open(m_result->directories[m_current].parent);
                        return true;
                    }
                    if (event.type == SDL_EVENT_KEY_DOWN && event.key.key == SDLK_ESCAPE && m_scan.showsResult())
                    {
                        m_scan.showPlaces();
                        return true;
                    }
                    return false;
                }
                void onHide() override { m_scan.blur(); }

                void render(ui::UiContext& ctx, const ui::Rect& rect) override
                {
                    const auto body = m_scan.render(ctx, rect);
                    if (!body.has_value())
                    {
                        return;
                    }
                    if (const auto latest = m_scan.result(); latest != m_result)
                    {
                        m_result = latest;
                        m_current = 0;
                        m_expanded = {0};
                        m_rowsDirty = true;
                        m_scroll = {};
                    }
                    if (body->w >= 700.0F)
                    {
                        const float treeW = std::clamp(body->w * 0.40F, 300.0F, 520.0F);
                        renderTree(ctx, ui::Rect{body->x, body->y, treeW, body->h});
                        renderMap(ctx, ui::Rect{body->x + treeW + kGap, body->y, body->w - treeW - kGap, body->h});
                    }
                    else
                    {
                        const float mapH = body->h * 0.5F;
                        renderMap(ctx, ui::Rect{body->x, body->y, body->w, mapH - kGap});
                        renderTree(ctx, ui::Rect{body->x, body->y + mapH, body->w, body->h - mapH});
                    }
                }

            private:
                struct Row
                {
                    std::uint32_t directory;
                    int depth;
                };

                void open(std::uint32_t directory)
                {
                    m_current = directory;
                    // make it visible in the tree
                    for (std::uint32_t i = directory; i != 0; i = m_result->directories[i].parent)
                    {
                        m_expanded.insert(m_result->directories[i].parent);
                    }
                    m_expanded.insert(directory);
                    m_rowsDirty = true;
                    m_reveal = true;
                }

                void buildRows()
                {
                    if (!m_rowsDirty)
                    {
                        return;
                    }
                    m_rowsDirty = false;
                    m_rows.clear();
                    std::vector<Row> stack{{0, 0}};
                    while (!stack.empty() && m_rows.size() < kMaxRows)
                    {
                        const Row row = stack.back();
                        stack.pop_back();
                        m_rows.push_back(row);
                        if (m_expanded.contains(row.directory))
                        {
                            const auto& children = m_result->directories[row.directory].children;
                            for (auto it = children.rbegin(); it != children.rend(); ++it)
                            {
                                stack.push_back({*it, row.depth + 1});
                            }
                        }
                    }
                }

                void renderTree(ui::UiContext& ctx, const ui::Rect& rect)
                {
                    ui::Renderer& r = ctx.r;
                    const auto& t = ctx.theme;
                    buildRows();
                    ui::drawPanel(r, rect, t);
                    r.drawText("Folders", rect.x + 18.0F, rect.y + 15.0F, t.text, 13.0F);
                    const ui::Rect body{rect.x + 8.0F, rect.y + 42.0F, rect.w - 16.0F, rect.h - 50.0F};
                    if (m_reveal)
                    {
                        m_reveal = false;
                        const auto it = std::find_if(m_rows.begin(), m_rows.end(), [this](const Row& row) { return row.directory == m_current; });
                        const float y = static_cast<float>(it - m_rows.begin()) * kRow;
                        if (it != m_rows.end() && (y < m_scroll.offset || y + kRow > m_scroll.offset + body.h))
                        {
                            m_scroll.offset = y - body.h * 0.3F;
                        }
                    }
                    const float width = ctx.beginScroll(body, static_cast<float>(m_rows.size()) * kRow, m_scroll);
                    const double total = std::max(1.0, static_cast<double>(m_result->totalBytes()));
                    for (auto i = static_cast<std::size_t>(m_scroll.offset / kRow); i < m_rows.size(); ++i)
                    {
                        const float y = body.y + static_cast<float>(i) * kRow - m_scroll.offset;
                        if (y >= body.bottom())
                        {
                            break;
                        }
                        const Row row = m_rows[i];
                        const auto& node = m_result->directories[row.directory];
                        const ui::Rect line{body.x, y, width, kRow};
                        const bool selected = row.directory == m_current;
                        if (selected || ctx.hovered(line))
                        {
                            r.fillRoundRect(line, 6.0F, selected ? ui::withAlpha(t.accent, 34) : t.panelAlt);
                        }
                        const std::string size = utils::formatBytes(node.totalBytes);
                        const float shareW = 54.0F;
                        ui::drawBar(r, ui::Rect{line.right() - 8.0F - shareW, y + 12.0F, shareW, 4.0F}, static_cast<double>(node.totalBytes) / total, t.accent, t);
                        const float sizeRight = line.right() - 16.0F - shareW;
                        ui::drawTextRight(r, sizeRight, y + 6.0F, size, t.text, 12.0F);
                        // deep trees stay readable
                        const float x = line.x + 8.0F + static_cast<float>(std::min(row.depth, 12)) * 13.0F;
                        ctx.addHit(line, [this, directory = row.directory](const ui::MouseClick&) { open(directory); });
                        if (!node.children.empty())
                        {
                            const bool expanded = m_expanded.contains(row.directory);
                            const float cx = x + 5.0F;
                            const float cy = y + kRow / 2.0F;
                            if (expanded)
                            {
                                r.drawPolyline({{cx - 4.0F, cy - 2.0F}, {cx, cy + 2.5F}, {cx + 4.0F, cy - 2.0F}}, {}, t.textDim, 1.4F);
                            }
                            else
                            {
                                r.drawPolyline({{cx - 2.0F, cy - 4.0F}, {cx + 2.5F, cy}, {cx - 2.0F, cy + 4.0F}}, {}, t.textDim, 1.4F);
                            }
                            ctx.addHit(ui::Rect{x - 6.0F, y, 22.0F, kRow}, [this, directory = row.directory](const ui::MouseClick&)
                            {
                                if (m_expanded.erase(directory) == 0)
                                {
                                    m_expanded.insert(directory);
                                }
                                m_rowsDirty = true;
                            });
                        }
                        const std::string name = row.directory == 0 ? m_result->root : node.name;
                        r.drawText(ui::fitText(r, name, sizeRight - r.textWidth(size, 12.0F) - x - 26.0F, 12.0F), x + 16.0F, y + 6.0F, selected ? t.text : (node.totalBytes == 0 ? t.textFaint : t.text), 12.0F);
                    }
                    ctx.endScroll();
                }

                struct Tile
                {
                    std::string name;
                    std::uint64_t bytes = 0;
                    std::int64_t directory = -1; // -1 = files or the rest
                };

                std::vector<Tile> tilesOf(std::uint32_t directory, std::size_t limit) const
                {
                    const auto& node = m_result->directories[directory];
                    std::vector<Tile> tiles;
                    std::uint64_t rest = 0;
                    std::size_t restCount = 0;
                    for (const auto child : node.children)
                    {
                        const auto& item = m_result->directories[child];
                        if (item.totalBytes == 0)
                        {
                            break; // sorted by size
                        }
                        if (tiles.size() < limit)
                        {
                            tiles.push_back({item.name, item.totalBytes, child});
                        }
                        else
                        {
                            rest += item.totalBytes;
                            ++restCount;
                        }
                    }
                    if (rest > 0)
                    {
                        tiles.push_back({std::to_string(restCount) + " smaller folders", rest, -1});
                    }
                    if (node.files > 0 && node.ownBytes > 0)
                    {
                        tiles.push_back({"Files in this folder", node.ownBytes, -1});
                    }
                    std::stable_sort(tiles.begin(), tiles.end(), [](const Tile& a, const Tile& b) { return a.bytes > b.bytes; });
                    return tiles;
                }

                static std::vector<ui::Rect> layout(const ui::Rect& area, const std::vector<Tile>& tiles)
                {
                    std::vector<double> weights;
                    weights.reserve(tiles.size());
                    for (const auto& tile : tiles)
                    {
                        weights.push_back(static_cast<double>(tile.bytes));
                    }
                    return ui::layoutTreemap(area, weights);
                }

                void renderMap(ui::UiContext& ctx, const ui::Rect& rect)
                {
                    ui::Renderer& r = ctx.r;
                    const auto& t = ctx.theme;
                    ui::drawPanel(r, rect, t);
                    renderBreadcrumb(ctx, ui::Rect{rect.x + 12.0F, rect.y + 8.0F, rect.w - 24.0F - 156.0F, 28.0F});
                    const std::string path = m_result->pathOf(m_current);
                    ui::button(ctx, ui::Rect{rect.right() - 12.0F - 148.0F, rect.y + 8.0F, 148.0F, 28.0F}, "Open in file manager", ui::ButtonKind::Secondary, [this, path] { m_services.showInFileManager(path); }, 12.0F);

                    const ui::Rect area{rect.x + 12.0F, rect.y + 44.0F, rect.w - 24.0F, rect.h - 56.0F};
                    const auto tiles = tilesOf(m_current, kMaxTiles);
                    if (tiles.empty() || area.empty())
                    {
                        ui::drawMessage(r, area, "This folder takes up no space", {}, t);
                        return;
                    }
                    const double total = std::max(1.0, static_cast<double>(m_result->directories[m_current].totalBytes));
                    const auto rects = layout(area, tiles);
                    for (std::size_t i = 0; i < tiles.size(); ++i)
                    {
                        const ui::Rect tile = rects[i].inset(1.0F, 1.0F);
                        if (tile.w < 1.0F || tile.h < 1.0F)
                        {
                            continue;
                        }
                        const bool folder = tiles[i].directory >= 0;
                        const bool hover = ctx.hovered(tile);
                        const ui::Color base = folder ? kPalette[i % kPalette.size()] : ui::Color{58, 64, 78, 255};
                        const float radius = std::min(5.0F, std::min(tile.w, tile.h) * 0.25F);
                        r.fillRoundRect(tile, radius, ui::mix(t.panel, base, hover ? 0.72F : 0.55F));
                        const bool labelled = tile.w >= 54.0F && tile.h >= 22.0F;
                        if (labelled)
                        {
                            const float textW = tile.w - 14.0F;
                            r.drawText(ui::fitText(r, tiles[i].name, textW, 12.0F), tile.x + 7.0F, tile.y + 5.0F, t.text, 12.0F);
                            if (tile.h >= 40.0F)
                            {
                                r.drawText(ui::fitText(r, utils::formatBytes(tiles[i].bytes), textW, 11.0F), tile.x + 7.0F, tile.y + 21.0F, ui::mix(base, t.text, 0.6F), 11.0F);
                            }
                        }
                        if (folder && tile.w >= 90.0F && tile.h >= 90.0F)
                        {
                            // a look inside: the next level as darker tiles
                            const auto inner = tilesOf(static_cast<std::uint32_t>(tiles[i].directory), 24);
                            const auto innerRects = layout(ui::Rect{tile.x + 5.0F, tile.y + 40.0F, tile.w - 10.0F, tile.h - 45.0F}, inner);
                            for (std::size_t k = 0; k < inner.size(); ++k)
                            {
                                const ui::Rect box = innerRects[k].inset(1.0F, 1.0F);
                                if (box.w < 3.0F || box.h < 3.0F)
                                {
                                    continue;
                                }
                                r.fillRoundRect(box, 3.0F, ui::mix(t.panel, base, inner[k].directory >= 0 ? 0.32F : 0.18F));
                                if (box.w >= 60.0F && box.h >= 20.0F)
                                {
                                    r.drawText(ui::fitText(r, inner[k].name, box.w - 10.0F, 11.0F), box.x + 5.0F, box.y + 4.0F, ui::mix(base, t.text, 0.55F), 11.0F);
                                }
                            }
                        }
                        if (hover)
                        {
                            ctx.setTooltip(tiles[i].name + "\n" + utils::formatBytes(tiles[i].bytes) + "  " + utils::formatPercent(static_cast<double>(tiles[i].bytes) / total * 100.0));
                        }
                        if (folder)
                        {
                            ctx.addHit(tile, [this, directory = static_cast<std::uint32_t>(tiles[i].directory)](const ui::MouseClick&) { open(directory); });
                        }
                    }
                }

                void renderBreadcrumb(ui::UiContext& ctx, const ui::Rect& rect)
                {
                    ui::Renderer& r = ctx.r;
                    const auto& t = ctx.theme;
                    std::vector<std::uint32_t> chain;
                    for (std::uint32_t i = m_current; i != 0; i = m_result->directories[i].parent)
                    {
                        chain.push_back(i);
                    }
                    chain.push_back(0);
                    std::reverse(chain.begin(), chain.end());
                    const auto label = [this, &r, &rect](std::uint32_t directory) { return ui::fitText(r, directory == 0 ? m_result->root : m_result->directories[directory].name, rect.w * 0.5F, 12.0F); };
                    // the end of the path matters most, so drop parts from the front
                    std::size_t first = chain.size();
                    float used = 0.0F;
                    while (first > 0)
                    {
                        const float w = r.textWidth(label(chain[first - 1]), 12.0F) + 26.0F;
                        if (used + w > rect.w && first < chain.size())
                        {
                            break;
                        }
                        used += w;
                        --first;
                    }
                    float x = rect.x;
                    for (std::size_t i = first; i < chain.size(); ++i)
                    {
                        const std::string text = label(chain[i]);
                        const ui::Rect item{x, rect.y, r.textWidth(text, 12.0F) + 12.0F, rect.h};
                        const bool last = i + 1 == chain.size();
                        const bool hover = !last && ctx.hovered(item);
                        if (hover)
                        {
                            r.fillRoundRect(item, 6.0F, t.panelAlt);
                        }
                        ui::drawTextCentered(r, item, text, last || hover ? t.text : t.textDim, 12.0F);
                        if (!last)
                        {
                            ctx.addHit(item, [this, directory = chain[i]](const ui::MouseClick&) { open(directory); });
                            const float cx = item.right() + 7.0F;
                            const float cy = rect.y + rect.h / 2.0F;
                            r.drawPolyline({{cx - 2.0F, cy - 3.5F}, {cx + 2.0F, cy}, {cx - 2.0F, cy + 3.5F}}, {}, t.textFaint, 1.3F);
                        }
                        x = item.right() + 14.0F;
                    }
                }

                ScanView& m_scan;
                std::shared_ptr<const storage::ScanResult> m_result;
                std::uint32_t m_current = 0;
                std::set<std::uint32_t> m_expanded;
                std::vector<Row> m_rows;
                bool m_rowsDirty = true;
                bool m_reveal = false;
                ui::ScrollState m_scroll;
        };
    }

    std::unique_ptr<DiskTab> makeDiskUsageTab(Services& services, ScanView& scan)
    {
        return std::make_unique<UsageTab>(services, scan);
    }
}
