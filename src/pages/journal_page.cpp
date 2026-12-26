#include "pages/page.hpp"
#include "pages/services.hpp"
#include "sysinfo/journal.hpp"
#include "ui/data_table.hpp"
#include "ui/font.hpp"
#include "ui/text_field.hpp"
#include "ui/widgets.hpp"
#include <SDL3/SDL.h>
#include <algorithm>
#include <array>
#include <ctime>
#include <iterator>

namespace computer_center::pages
{
    namespace
    {
        using sysinfo::JournalEntry;
        using sysinfo::JournalQuery;
        using Clock = std::chrono::steady_clock;

        constexpr float kGap = 14.0F;
        constexpr std::array<std::size_t, 3> kLimits{1000, 5000, 20000};
        constexpr std::array<std::pair<const char*, int>, 3> kLevels{{{"Everything", 7}, {"Warnings", 4}, {"Errors", 3}}};
        constexpr auto kFollowInterval = std::chrono::seconds(2);
        constexpr auto kTypingPause = std::chrono::milliseconds(400);

        std::string timeText(std::int64_t microseconds)
        {
            const auto seconds = static_cast<std::time_t>(microseconds / 1000000);
            std::tm parts{};
            char text[32];
            return ::localtime_r(&seconds, &parts) != nullptr && std::strftime(text, sizeof(text), "%Y-%m-%d %H:%M:%S", &parts) > 0 ? text : "N/A";
        }

        ui::Color levelColor(int priority, const ui::Theme& t)
        {
            return priority <= 3 ? t.crit : (priority == 4 ? t.warn : (priority == 7 ? t.textFaint : t.muted));
        }

        // breaks at spaces, and inside words that are longer than a line
        std::vector<std::string> wrap(const ui::Renderer& r, const std::string& text, float width, float size)
        {
            constexpr std::size_t kMostLines = 400;
            std::vector<std::string> lines;
            std::string line;
            float used = 0.0F;
            std::size_t space = std::string::npos; // last place to break in the line
            for (std::size_t i = 0; i < text.size() && lines.size() < kMostLines;)
            {
                const std::size_t start = i;
                (void)ui::decodeUtf8(text, i);
                const std::string character = text.substr(start, i - start);
                if (character == "\n")
                {
                    lines.push_back(std::exchange(line, {}));
                    used = 0.0F;
                    space = std::string::npos;
                    continue;
                }
                const float w = r.textWidth(character, size);
                if (used + w > width && !line.empty())
                {
                    std::string rest;
                    if (space != std::string::npos)
                    {
                        rest = line.substr(space + 1);
                        line.resize(space);
                    }
                    lines.push_back(std::exchange(line, std::move(rest)));
                    used = r.textWidth(line, size);
                    space = std::string::npos;
                }
                if (character == " ")
                {
                    space = line.size();
                }
                line += character;
                used += w;
            }
            lines.push_back(line);
            return lines;
        }

        class JournalPage final : public Page
        {
            public:
                explicit JournalPage(Services& services): Page(services) { m_filter.setMaxLength(200); }
                ~JournalPage() override { cancel(); }
                const char* id() const override { return "journal"; }
                const char* title() const override { return "System log"; }

                void onShow() override { reload(); }
                void onRefresh() override { reload(); }

                void onHide() override
                {
                    m_filter.blur();
                    cancel();
                }

                ui::TextParts summary(const ui::Theme& t) const override
                {
                    if (!m_loaded)
                    {
                        return {};
                    }
                    const std::string count = std::to_string(m_rows.size());
                    return {{more() ? count + " newest entries" : count + (m_rows.size() == 1 ? " entry" : " entries"), t.textDim}};
                }

                std::vector<HeaderAction> actions() override
                {
                    std::vector<HeaderAction> result;
                    if (more() && m_limit + 1 < kLimits.size())
                    {
                        result.push_back({"Load older", [this]
                        {
                            ++m_limit;
                            reload();
                        }, m_job == nullptr});
                    }
                    return result;
                }

                bool onEvent(const SDL_Event& event) override
                {
                    if (m_filter.focused())
                    {
                        const auto result = m_filter.onEvent(event);
                        if (result == ui::TextField::Result::Cancelled)
                        {
                            m_filter.setText({});
                        }
                        if (result == ui::TextField::Result::Submitted || result == ui::TextField::Result::Cancelled)
                        {
                            m_filter.blur();
                        }
                        m_typedAt = Clock::now();
                        return result != ui::TextField::Result::Ignored;
                    }
                    if (event.type != SDL_EVENT_KEY_DOWN)
                    {
                        return false;
                    }
                    const bool ctrl = (event.key.mod & SDL_KMOD_CTRL) != 0;
                    if (ctrl && event.key.key == SDLK_F)
                    {
                        m_filter.focus();
                        return true;
                    }
                    if (ctrl && event.key.key == SDLK_C && selected() != nullptr)
                    {
                        copy(*selected());
                        return true;
                    }
                    if (event.key.key == SDLK_ESCAPE && m_table.selected >= 0)
                    {
                        m_table.selected = -1;
                        return true;
                    }
                    if ((event.key.key == SDLK_UP || event.key.key == SDLK_DOWN) && !m_rows.empty())
                    {
                        move(event.key.key == SDLK_UP ? -1 : 1);
                        return true;
                    }
                    return false;
                }

                void render(ui::UiContext& ctx, const ui::Rect& rect) override
                {
                    receive();
                    follow(ctx);
                    const auto& t = ctx.theme;
                    constexpr float kBar = 32.0F;
                    // the search gets its own line in a narrow window
                    const bool narrow = rect.w < 850.0F;
                    const float bars = narrow ? 2.0F * kBar + 10.0F : kBar;
                    toolbar(ctx, ui::Rect{rect.x, rect.y, rect.w, kBar}, narrow);
                    ui::Rect area{rect.x, rect.y + bars + kGap, rect.w, rect.h - bars - kGap};
                    if (m_restricted)
                    {
                        const ui::Rect note{area.x, area.y, area.w, 34.0F};
                        ctx.r.fillRoundRect(note, t.radiusSmall, ui::withAlpha(t.warn, 24));
                        ctx.r.drawText(ui::fitText(ctx.r, "Only your own messages are shown. Members of the group systemd-journal see the whole system.", note.w - 28.0F, 12.0F), note.x + 14.0F, note.y + 10.0F, t.warn, 12.0F);
                        area.y += 34.0F + kGap;
                        area.h -= 34.0F + kGap;
                    }
                    const JournalEntry* entry = selected();
                    if (entry != nullptr)
                    {
                        const float h = std::clamp(area.h * 0.36F, 150.0F, 260.0F);
                        area.h -= h + kGap;
                        details(ctx, ui::Rect{area.x, area.bottom() + kGap, area.w, h}, *entry);
                    }
                    table(ctx, area);
                }

            private:
                struct Row
                {
                    std::int64_t id;
                    JournalEntry entry;
                };

                // one run of journalctl
                struct Job
                {
                    std::atomic<bool> cancelled{false};
                    bool newerOnly = false;
                    AsyncValue<sysinfo::JournalResult> result;
                };

                [[nodiscard]] bool more() const { return m_loadedCount >= kLimits[m_limit]; }

                [[nodiscard]] const JournalEntry* selected() const
                {
                    const auto it = std::find_if(m_rows.begin(), m_rows.end(), [this](const Row& row) { return row.id == m_table.selected; });
                    return it != m_rows.end() ? &it->entry : nullptr;
                }

                void cancel()
                {
                    if (m_job != nullptr)
                    {
                        m_job->cancelled = true;
                        m_job.reset();
                    }
                }

                void start(JournalQuery query)
                {
                    auto job = std::make_shared<Job>();
                    job->newerOnly = !query.afterCursor.empty();
                    m_job = job;
                    m_checkedAt = Clock::now();
                    m_worker.post([job, query = std::move(query), wake = m_services.wake]
                    {
                        if (!job->cancelled)
                        {
                            job->result.set(sysinfo::readJournal(query, &job->cancelled));
                            wake();
                        }
                    });
                }

                void reload()
                {
                    cancel();
                    m_query.text = m_filter.text();
                    m_query.limit = kLimits[m_limit];
                    m_query.afterCursor.clear();
                    m_reloading = true;
                    start(m_query);
                }

                // other entries than before
                void changed()
                {
                    m_limit = 0;
                    reload();
                }

                void receive()
                {
                    const auto result = m_job != nullptr ? m_job->result.get() : nullptr;
                    if (result == nullptr)
                    {
                        return;
                    }
                    const bool newerOnly = m_job->newerOnly;
                    m_job.reset();
                    m_checkedAt = Clock::now();
                    std::vector<Row> rows;
                    rows.reserve(result->entries.size() + (newerOnly ? m_rows.size() : 0));
                    if (newerOnly)
                    {
                        for (const auto& entry : result->entries)
                        {
                            rows.push_back({m_nextId++, entry});
                        }
                        if (rows.empty())
                        {
                            return;
                        }
                        // whoever reads older entries stays where they are
                        if (m_table.scroll.offset > 0.5F)
                        {
                            const float added = static_cast<float>(rows.size()) * ui::kTableRowHeight;
                            m_table.scroll.offset += added;
                            m_table.scroll.max += added;
                        }
                        m_cursor = rows.front().entry.cursor;
                        std::move(m_rows.begin(), m_rows.end(), std::back_inserter(rows));
                        rows.resize(std::min(rows.size(), kLimits.back() + 5000));
                        m_rows = std::move(rows);
                        return;
                    }
                    // keep the selected entry when the same ones were read again
                    const JournalEntry* before = selected();
                    const std::string kept = before != nullptr ? before->cursor : "";
                    m_table.selected = -1;
                    for (const auto& entry : result->entries)
                    {
                        if (!kept.empty() && entry.cursor == kept)
                        {
                            m_table.selected = m_nextId;
                        }
                        rows.push_back({m_nextId++, entry});
                    }
                    m_rows = std::move(rows);
                    m_cursor = m_rows.empty() ? "" : m_rows.front().entry.cursor;
                    m_loadedCount = m_rows.size();
                    m_error = result->error;
                    m_restricted = result->restricted;
                    m_reloading = false;
                    m_loaded = true;
                }

                void follow(ui::UiContext& ctx)
                {
                    const auto now = Clock::now();
                    if (m_filter.text() != m_query.text)
                    {
                        if (now - m_typedAt >= kTypingPause || !m_filter.focused())
                        {
                            changed();
                        }
                        else
                        {
                            ctx.requestFrameIn(100);
                        }
                        return;
                    }
                    // the previous start does not grow any more
                    if (m_job != nullptr || !m_loaded || !m_error.empty() || !m_services.isMonitoring() || m_query.period == JournalQuery::Period::PreviousStart || now - m_checkedAt < kFollowInterval)
                    {
                        return;
                    }
                    JournalQuery query = m_query;
                    query.afterCursor = m_cursor; // empty when nothing was found so far
                    start(query);
                }

                void move(int step)
                {
                    const auto it = std::find_if(m_rows.begin(), m_rows.end(), [this](const Row& row) { return row.id == m_table.selected; });
                    const auto last = static_cast<std::ptrdiff_t>(m_rows.size()) - 1;
                    const auto index = it == m_rows.end() ? 0 : std::clamp<std::ptrdiff_t>(it - m_rows.begin() + step, 0, last);
                    m_table.selected = m_rows[static_cast<std::size_t>(index)].id;
                    m_detailsScroll = {};
                    const float top = static_cast<float>(index) * ui::kTableRowHeight;
                    m_table.scroll.offset = std::clamp(m_table.scroll.offset, std::max(0.0F, top + ui::kTableRowHeight - m_listHeight), top);
                }

                void copy(const JournalEntry& entry) const
                {
                    const std::string text = timeText(entry.timeUs) + " " + entry.source + (entry.pid.empty() ? "" : "[" + entry.pid + "]") + ": " + entry.message;
                    m_services.message(SDL_SetClipboardText(text.c_str()) ? "Entry copied to the clipboard" : std::string("Cannot use the clipboard: ") + SDL_GetError());
                }

                void toolbar(ui::UiContext& ctx, const ui::Rect& rect, bool narrow)
                {
                    float x = rect.x;
                    std::vector<std::string> levels;
                    int active = 0;
                    for (std::size_t i = 0; i < kLevels.size(); ++i)
                    {
                        levels.emplace_back(kLevels[i].first);
                        active = kLevels[i].second == m_query.maxPriority ? static_cast<int>(i) : active;
                    }
                    ui::segmented(ctx, ui::Rect{x, rect.y, 236.0F, rect.h}, levels, active, [this](int index)
                    {
                        m_query.maxPriority = kLevels[static_cast<std::size_t>(index)].second;
                        changed();
                    });
                    x += 236.0F + 10.0F;
                    ui::segmented(ctx, ui::Rect{x, rect.y, 244.0F, rect.h}, {"This start", "Previous", "All time"}, static_cast<int>(m_query.period), [this](int index)
                    {
                        m_query.period = static_cast<JournalQuery::Period>(index);
                        changed();
                    });
                    x += 244.0F + 10.0F;
                    if (!m_query.source.empty())
                    {
                        const std::string label = ui::fitText(ctx.r, m_query.source, 90.0F, 12.0F) + "  \xC3\x97";
                        const float w = ctx.r.textWidth(label, 12.0F) + 22.0F;
                        ui::button(ctx, ui::Rect{x, rect.y, w, rect.h}, label, ui::ButtonKind::Secondary, [this]
                        {
                            m_query.source.clear();
                            changed();
                        }, 12.0F);
                        if (ctx.hovered(ui::Rect{x, rect.y, w, rect.h}))
                        {
                            ctx.setTooltip("Only messages of " + m_query.source + ". Click to show all sources.");
                        }
                        x += w + 10.0F;
                    }
                    else
                    {
                        ui::button(ctx, ui::Rect{x, rect.y, 70.0F, rect.h}, "Kernel", m_query.kernelOnly ? ui::ButtonKind::Primary : ui::ButtonKind::Secondary, [this]
                        {
                            m_query.kernelOnly = !m_query.kernelOnly;
                            changed();
                        }, 12.0F);
                        x += 80.0F;
                    }
                    const float w = narrow ? rect.w : std::min(340.0F, rect.right() - x);
                    const ui::Rect field{rect.right() - w, narrow ? rect.bottom() + 10.0F : rect.y, w, rect.h};
                    m_filter.render(ctx, field, w > 230.0F ? "Find, -word leaves out (Ctrl+F)" : "Find (Ctrl+F)");
                    if (ctx.hovered(field) && !m_filter.focused())
                    {
                        ctx.setTooltip("Words of the message. A word with a minus hides messages that contain it, for example -UFW");
                    }
                }

                void table(ui::UiContext& ctx, const ui::Rect& rect)
                {
                    const auto& t = ctx.theme;
                    ui::drawPanel(ctx.r, rect, t);
                    const ui::Rect list{rect.x + 8.0F, rect.y + 8.0F, rect.w - 16.0F, rect.h - 16.0F};
                    m_listHeight = list.h - ui::kTableHeaderHeight;
                    if (m_rows.empty())
                    {
                        const bool waiting = m_reloading || !m_loaded;
                        ui::drawMessage(ctx.r, list, waiting ? "Reading the log\xE2\x80\xA6" : (m_error.empty() ? "Nothing found" : "The log cannot be read"), waiting ? "" : m_error, t);
                        return;
                    }
                    const std::vector<ui::TableColumn> columns = {
                        {"Time", 166.0F, 0.0F, false, false},
                        {"Level", 78.0F, 0.0F, false, false, false, 560.0F},
                        {"Source", 130.0F, 0.12F, false, false},
                        {"Message", 200.0F, 1.0F, false, false},
                    };
                    ui::TableModel model;
                    model.rows = m_rows.size();
                    model.id = [this](std::size_t row) { return m_rows[row].id; };
                    model.onClick = [this](std::size_t row, int clicks)
                    {
                        m_filter.blur();
                        if (clicks == 1 && row < m_rows.size())
                        {
                            m_table.selected = m_table.selected == m_rows[row].id ? -1 : m_rows[row].id;
                            m_detailsScroll = {};
                        }
                    };
                    model.cell = [this, &t](std::size_t row, int column) -> ui::TableCell
                    {
                        const auto& entry = m_rows[row].entry;
                        switch (column)
                        {
                            case 0: return {timeText(entry.timeUs), t.textDim};
                            case 1: return {sysinfo::priorityName(entry.priority), levelColor(entry.priority, t)};
                            case 2: return {entry.source, t.textDim};
                            default: return {entry.message.substr(0, std::min<std::size_t>(entry.message.find('\n'), 400)), entry.priority <= 4 ? t.text : t.textDim};
                        }
                    };
                    ui::dataTable(ctx, list, columns, model, m_table);
                }

                void details(ui::UiContext& ctx, const ui::Rect& rect, const JournalEntry& entry)
                {
                    ui::Renderer& r = ctx.r;
                    const auto& t = ctx.theme;
                    ui::drawPanel(r, rect, t);
                    float right = rect.right() - 14.0F;
                    const auto action = [&](const std::string& label, std::function<void()> run)
                    {
                        const float w = r.textWidth(label, 12.0F) + 22.0F;
                        right -= w;
                        ui::button(ctx, ui::Rect{right, rect.y + 11.0F, w, 28.0F}, label, ui::ButtonKind::Secondary, std::move(run), 12.0F);
                        right -= 8.0F;
                    };
                    action("Copy", [this, entry] { copy(entry); });
                    if (m_query.source != entry.source && !entry.source.empty())
                    {
                        action("Only this source", [this, source = entry.source]
                        {
                            m_query.source = source;
                            m_query.kernelOnly = false;
                            changed();
                        });
                    }
                    const std::string level = sysinfo::priorityName(entry.priority);
                    const ui::Color color = levelColor(entry.priority, t);
                    float x = rect.x + 18.0F;
                    x += ui::drawPill(r, x, rect.y + 15.0F, 20.0F, level, color, ui::withAlpha(color, 30), 11.0F, true) + 12.0F;
                    std::string about = entry.source + (entry.pid.empty() ? "" : " (" + entry.pid + ")") + "    " + timeText(entry.timeUs);
                    if (!entry.unit.empty() && entry.unit != entry.source + ".service")
                    {
                        about += "    " + entry.unit;
                    }
                    r.drawText(ui::fitText(r, about, right - x - 6.0F, 12.0F), x, rect.y + 18.0F, t.textDim, 12.0F);

                    constexpr float kLine = 18.0F;
                    const ui::Rect body{rect.x + 18.0F, rect.y + 50.0F, rect.w - 32.0F, rect.h - 60.0F};
                    if (m_wrappedFor != m_table.selected || m_wrappedWidth != body.w)
                    {
                        m_wrappedFor = m_table.selected;
                        m_wrappedWidth = body.w;
                        m_wrapped = wrap(r, entry.message, body.w - 18.0F, 13.0F);
                    }
                    (void)ctx.beginScroll(body, static_cast<float>(m_wrapped.size()) * kLine, m_detailsScroll);
                    float y = body.y - m_detailsScroll.offset;
                    for (const auto& line : m_wrapped)
                    {
                        if (y + kLine > body.y && y < body.bottom())
                        {
                            r.drawText(line, body.x, y, t.text, 13.0F);
                        }
                        y += kLine;
                    }
                    ctx.endScroll();
                }

                JournalQuery m_query;
                ui::TextField m_filter;
                Clock::time_point m_typedAt{};
                Clock::time_point m_checkedAt{};
                std::vector<Row> m_rows; // newest first
                std::int64_t m_nextId = 0;
                std::string m_cursor; // of the newest entry
                std::string m_error;
                std::size_t m_limit = 0; // index of kLimits
                std::size_t m_loadedCount = 0;
                bool m_loaded = false;
                bool m_reloading = false;
                bool m_restricted = false;
                ui::TableState m_table;
                float m_listHeight = 0.0F;
                std::vector<std::string> m_wrapped;
                std::int64_t m_wrappedFor = -1;
                float m_wrappedWidth = 0.0F;
                ui::ScrollState m_detailsScroll;
                std::shared_ptr<Job> m_job;
                Worker m_worker; // a long search must not hold up the other pages
        };
    }

    std::unique_ptr<Page> makeJournalPage(Services& services)
    {
        return std::make_unique<JournalPage>(services);
    }
}
