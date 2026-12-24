#include "pages/process_table.hpp"
#include "collectors/processes.hpp"
#include "ui/widgets.hpp"
#include "utils/format.hpp"
#include "utils/parse.hpp"
#include <algorithm>
#include <cstdio>

namespace computer_center::pages
{
    namespace
    {
        const std::string& nameOf(const models::ProcessInfo& process)
        {
            return process.app.empty() ? process.command : process.app;
        }

        const char* stateName(char state)
        {
            switch (state)
            {
                case 'R': return "Running";
                case 'S': return "Sleeping";
                case 'D': return "Disk wait";
                case 'Z': return "Zombie";
                case 'T': case 't': return "Stopped";
                case 'I': return "Idle";
                default: return "?";
            }
        }

        template <typename T>
        int compare(const T& a, const T& b)
        {
            return a < b ? -1 : (b < a ? 1 : 0);
        }

        int compareBy(int column, const models::ProcessInfo& a, const models::ProcessInfo& b)
        {
            switch (static_cast<ProcessTable::Column>(column))
            {
                case ProcessTable::Column::Pid: return compare(a.pid, b.pid);
                case ProcessTable::Column::Name: return compare(nameOf(a), nameOf(b));
                case ProcessTable::Column::User: return compare(a.user, b.user);
                case ProcessTable::Column::Cpu: return compare(a.cpuPercent, b.cpuPercent);
                case ProcessTable::Column::Memory:
                case ProcessTable::Column::Resident: return compare(a.rssKb, b.rssKb);
                case ProcessTable::Column::Threads: return compare(a.threads, b.threads);
                case ProcessTable::Column::State: return compare(a.state, b.state);
                default: return 0;
            }
        }
    }

    ProcessTable::ProcessTable(Services& services, Column sortColumn): m_services(services)
    {
        m_table.sortColumn = static_cast<int>(sortColumn);
        m_filter.setMaxLength(100);
    }

    void ProcessTable::update()
    {
        const auto latest = m_services.state.system.latest()->processes;
        if (latest == m_snapshot && m_sortedColumn == m_table.sortColumn && m_sortedDescending == m_table.descending && m_sortedFilter == m_filter.text())
        {
            return;
        }
        m_snapshot = latest;
        m_sortedColumn = m_table.sortColumn;
        m_sortedDescending = m_table.descending;
        m_sortedFilter = m_filter.text();
        m_rows.clear();
        const auto& processes = m_snapshot->processes;
        for (std::size_t i = 0; i < processes.size(); ++i)
        {
            const auto& process = processes[i];
            if (m_sortedFilter.empty() || utils::containsCaseInsensitive(process.command, m_sortedFilter) || utils::containsCaseInsensitive(process.app, m_sortedFilter) || utils::containsCaseInsensitive(process.user, m_sortedFilter)
                || std::to_string(process.pid) == m_sortedFilter)
            {
                m_rows.push_back(i);
            }
        }
        std::sort(m_rows.begin(), m_rows.end(), [&](std::size_t a, std::size_t b)
        {
            const int order = compareBy(m_sortedColumn, processes[a], processes[b]);
            // the PID keeps equal rows from jumping around
            return order != 0 ? (m_sortedDescending ? order > 0 : order < 0) : processes[a].pid < processes[b].pid;
        });
    }

    void ProcessTable::select(std::int32_t pid)
    {
        if (m_table.selected == pid)
        {
            m_table.selected = -1;
            return;
        }
        m_table.selected = pid;
        m_details = std::make_shared<AsyncValue<Details>>(); // late results of another process go nowhere
        m_detailsFor = nullptr;
    }

    void ProcessTable::requestDetails()
    {
        // once per process snapshot
        if (m_table.selected < 0 || m_detailsFor == m_snapshot.get())
        {
            return;
        }
        m_detailsFor = m_snapshot.get();
        m_services.worker.post([target = m_details, pid = static_cast<std::int32_t>(m_table.selected), wake = m_services.wake]
        {
            target->set(collectors::ProcessCollector::readDetails(pid));
            wake();
        });
    }

    bool ProcessTable::onEvent(const SDL_Event& event)
    {
        if (!m_filter.focused())
        {
            if (event.type == SDL_EVENT_KEY_DOWN && event.key.key == SDLK_F && (event.key.mod & SDL_KMOD_CTRL) != 0)
            {
                m_filter.focus();
                return true;
            }
            if (event.type == SDL_EVENT_KEY_DOWN && event.key.key == SDLK_ESCAPE && m_table.selected >= 0)
            {
                m_table.selected = -1;
                return true;
            }
            return false;
        }
        const auto result = m_filter.onEvent(event);
        if (result == ui::TextField::Result::Cancelled)
        {
            m_filter.setText({});
        }
        if (result == ui::TextField::Result::Submitted || result == ui::TextField::Result::Cancelled)
        {
            m_filter.blur();
        }
        return result != ui::TextField::Result::Ignored;
    }

    void ProcessTable::render(ui::UiContext& ctx, const ui::Rect& rect)
    {
        const ui::Theme& t = ctx.theme;
        update();
        ui::drawPanel(ctx.r, rect, t);
        ctx.r.drawText("Processes", rect.x + 18.0F, rect.y + 16.0F, t.text, 13.0F);
        const std::string count = std::to_string(m_rows.size()) + (m_filter.text().empty() ? "" : " of " + std::to_string(m_snapshot->processes.size()));
        ctx.r.drawText(count, rect.x + 18.0F + ctx.r.textWidth("Processes", 13.0F) + 10.0F, rect.y + 17.0F, t.textFaint, 12.0F);
        const float filterW = std::min(240.0F, rect.w * 0.4F);
        m_filter.render(ctx, ui::Rect{rect.right() - 14.0F - filterW, rect.y + 9.0F, filterW, 30.0F}, "Filter (Ctrl+F)");

        ui::Rect list{rect.x + 8.0F, rect.y + 46.0F, rect.w - 16.0F, rect.h - 54.0F};
        if (m_table.selected >= 0)
        {
            requestDetails();
            if (rect.w >= 760.0F)
            {
                const float w = std::clamp(rect.w * 0.34F, 280.0F, 380.0F);
                list.w -= w + 10.0F;
                renderDetails(ctx, ui::Rect{list.right() + 10.0F, list.y, w, list.h});
            }
            else if (list.h > 260.0F)
            {
                const float h = std::min(190.0F, list.h * 0.5F);
                list.h -= h + 10.0F;
                renderDetails(ctx, ui::Rect{list.x, list.bottom() + 10.0F, list.w, h});
            }
        }

        const std::vector<ui::TableColumn> columns = {
            {"PID", 70.0F, 0.0F, true, true, false, 520.0F},
            {"Name", 130.0F, 3.0F, false, true, false},
            {"User", 80.0F, 0.6F, false, true, false, 600.0F},
            {"CPU", 74.0F, 0.2F, true, true, true},
            {"Memory", 78.0F, 0.2F, true, true, true, 460.0F},
            {"Resident", 88.0F, 0.2F, true, true, true},
            {"Threads", 72.0F, 0.0F, true, true, true, 680.0F},
            {"State", 84.0F, 0.0F, false, true, false, 760.0F},
        };
        ui::TableModel model;
        model.rows = m_rows.size();
        model.emptyText = m_snapshot->available ? "No process matches the filter" : "Reading processes\xE2\x80\xA6";
        model.id = [this](std::size_t row) { return static_cast<std::int64_t>(m_snapshot->processes[m_rows[row]].pid); };
        model.onClick = [this](std::size_t row, int clicks)
        {
            m_filter.blur();
            if (clicks == 1 && row < m_rows.size())
            {
                select(m_snapshot->processes[m_rows[row]].pid);
            }
        };
        model.cell = [this, &t](std::size_t row, int column) -> ui::TableCell
        {
            const auto& process = m_snapshot->processes[m_rows[row]];
            switch (static_cast<ProcessTable::Column>(column))
            {
                case Column::Pid: return {std::to_string(process.pid), t.textDim};
                case Column::Name: return {nameOf(process), process.kernelThread ? t.textDim : t.text};
                case Column::User: return {process.user, t.textDim};
                case Column::Cpu: return {utils::formatPercent(process.cpuPercent), t.cpu, std::min(1.0, process.cpuPercent / 100.0)};
                case Column::Memory: return {utils::formatPercent(process.memoryPercent), t.textDim};
                case Column::Resident:
                {
                    const double share = m_snapshot->totalMemoryKb > 0 ? static_cast<double>(process.rssKb) / static_cast<double>(m_snapshot->totalMemoryKb) : 0.0;
                    return {process.rssKb > 0 ? utils::formatBytes(process.rssKb * 1024U) : "-", t.memory, share};
                }
                case Column::Threads: return {std::to_string(process.threads), t.textDim};
                case Column::State: return {stateName(process.state), process.state == 'D' || process.state == 'Z' ? t.warn : t.textDim};
                default: return {};
            }
        };
        ui::dataTable(ctx, list, columns, model, m_table);
    }

    void ProcessTable::renderDetails(ui::UiContext& ctx, const ui::Rect& rect)
    {
        const ui::Theme& t = ctx.theme;
        ctx.r.fillRoundRect(rect, t.radiusSmall, t.inset);
        const auto loaded = m_details->get();
        if (loaded == nullptr)
        {
            ui::drawMessage(ctx.r, rect, "Reading\xE2\x80\xA6", {}, t);
            return;
        }
        const auto details = *loaded;
        if (details == nullptr)
        {
            ui::drawMessage(ctx.r, rect, "The process has ended", {}, t);
            return;
        }
        const auto bytes = [](std::uint64_t kilobytes) { return utils::formatBytes(kilobytes * 1024U); };
        const std::string command = details->command.empty() ? details->exe : details->command;
        const std::vector<ui::KeyValue> rows = {
            {"PID", std::to_string(details->pid) + "  (parent " + std::to_string(details->ppid) + ")", t.text},
            {"Resident (RSS)", bytes(details->rssKb), t.text},
            // shared pages are divided among the processes that use them
            {"Proportional (PSS)", details->pssAvailable ? bytes(details->pssKb) : "N/A", details->pssAvailable ? t.text : t.textFaint},
            {"Swapped", bytes(details->swapKb), t.text},
            {"Virtual", bytes(details->virtualKb), t.textDim},
            {"CPU time", details->cpuTime, t.text},
            {"Started", details->startTime, t.textDim},
            {"Threads", std::to_string(details->threads), t.textDim},
            {"Open files", details->openFds >= 0 ? std::to_string(details->openFds) : "N/A", t.textDim},
            {"Disk read / written", details->ioAvailable ? utils::formatBytes(details->ioReadBytes) + " / " + utils::formatBytes(details->ioWriteBytes) : "N/A", t.textDim},
            {"Priority / nice", std::to_string(details->priority) + " / " + std::to_string(details->nice), t.textDim},
            {"User", details->user, t.textDim},
            {"Folder", details->cwd.empty() ? "N/A" : details->cwd, t.textDim},
            {"Command", command.empty() ? "N/A" : command, t.textDim},
        };
        ctx.pushClip(rect);
        ui::drawKeyValueRows(ctx, ui::Rect{rect.x + 14.0F, rect.y + 6.0F, rect.w - 28.0F, rect.h - 12.0F}, rows);
        ctx.popClip();
    }
}
