#include "pages/page.hpp"
#include "pages/process_table.hpp"
#include "ui/components.hpp"
#include "utils/format.hpp"
#include <algorithm>
#include <cstdio>

namespace computer_center::pages
{
    namespace
    {
        constexpr float kGap = 14.0F;

        class CpuPage final : public Page
        {
            public:
                explicit CpuPage(Services& services): Page(services), m_processes(services, ProcessTable::Column::Cpu) {}
                const char* id() const override { return "cpu"; }
                const char* title() const override { return "CPU"; }
                bool hasCharts() const override { return true; }
                bool onEvent(const SDL_Event& event) override { return m_processes.onEvent(event); }
                void onHide() override { m_processes.blur(); }

                ui::TextParts summary(const ui::Theme& t) const override
                {
                    const auto cpu = m_services.state.system.latest()->cpu;
                    ui::TextParts parts;
                    if (const auto hardware = m_services.facts.hardware(); hardware != nullptr && !hardware->cpu.model.empty())
                    {
                        parts.emplace_back(hardware->cpu.model, t.textDim);
                    }
                    if (cpu->logicalCores > 0)
                    {
                        parts.emplace_back(std::to_string(cpu->physicalCores) + " cores, " + std::to_string(cpu->logicalCores) + " threads", t.textDim);
                    }
                    return parts;
                }

                void render(ui::UiContext& ctx, const ui::Rect& rect) override
                {
                    const auto snapshot = m_services.state.system.latest();
                    const auto& cpu = *snapshot->cpu;
                    constexpr float kChart = 250.0F;
                    constexpr float kMinTable = 320.0F;
                    // the width with a scrollbar decides, so that the layout does not flicker
                    const float grid = ui::coreGridHeight(rect.w - 14.0F - 36.0F, cpu.cores.size()) + 58.0F;
                    const float fixed = kChart + grid + 2.0F * kGap;
                    const float content = fixed + kMinTable;
                    const float width = ctx.beginScroll(rect, content, m_scroll);
                    float y = rect.y - m_scroll.offset;

                    const bool side = width >= 760.0F;
                    const float factsW = side ? 270.0F : 0.0F;
                    chart(ctx, ui::Rect{rect.x, y, width - (side ? factsW + kGap : 0.0F), kChart}, cpu);
                    if (side)
                    {
                        facts(ctx, ui::Rect{rect.x + width - factsW, y, factsW, kChart}, cpu);
                    }
                    y += kChart + kGap;

                    const ui::Rect cores{rect.x, y, width, grid};
                    ui::drawPanel(ctx.r, cores, ctx.theme);
                    ctx.r.drawText("Threads", cores.x + 18.0F, cores.y + 15.0F, ctx.theme.text, 13.0F);
                    if (!cpu.cores.empty())
                    {
                        ui::coreGrid(ctx, ui::Rect{cores.x + 18.0F, cores.y + 42.0F, cores.w - 36.0F, cores.h - 58.0F}, cpu.cores);
                    }
                    y += grid + kGap;
                    m_processes.render(ctx, ui::Rect{rect.x, y, width, std::max(kMinTable, rect.h - fixed)});
                    ctx.endScroll();
                }

            private:
                void chart(ui::UiContext& ctx, const ui::Rect& rect, const models::CpuSnapshot& cpu) const
                {
                    const auto& t = ctx.theme;
                    ui::drawPanel(ctx.r, rect, t);
                    ctx.r.drawText(cpu.usage.valid ? utils::formatPercent(cpu.usage.total) : "N/A", rect.x + 18.0F, rect.y + 13.0F, t.text, 22.0F);
                    std::vector<ui::ChartSeries> series = {
                        {"Total", t.cpu, m_services.history("cpu.total")},
                        {"User", t.good, m_services.history("cpu.user"), false},
                        {"System", t.warn, m_services.history("cpu.system"), false},
                        {"I/O wait", t.crit, m_services.history("cpu.iowait"), false},
                    };
                    if (cpu.usage.steal > 0.0)
                    {
                        // only virtual machines ever lose time to their host
                        series.push_back({"Steal", t.gpu, m_services.history("cpu.steal"), false});
                    }
                    ui::drawLegend(ctx.r, rect.x + 110.0F, rect.y + 20.0F, series, ui::Unit::Percent, t);
                    ui::ChartOptions options;
                    options.windowSec = m_services.windowSeconds();
                    options.fixedMin = 0.0;
                    options.fixedMax = 100.0;
                    ui::drawTimeSeriesChart(ctx, ui::Rect{rect.x + 10.0F, rect.y + 48.0F, rect.w - 24.0F, rect.h - 58.0F}, series, options);
                }

                void facts(ui::UiContext& ctx, const ui::Rect& rect, const models::CpuSnapshot& cpu) const
                {
                    const auto& t = ctx.theme;
                    char load[64];
                    std::snprintf(load, sizeof(load), "%.2f  %.2f  %.2f", cpu.loadAverage[0], cpu.loadAverage[1], cpu.loadAverage[2]);
                    char pressure[64] = "N/A";
                    if (cpu.pressure.available)
                    {
                        std::snprintf(pressure, sizeof(pressure), "%.1f%%  %.1f%%", cpu.pressure.someAvg10, cpu.pressure.someAvg60);
                    }
                    const auto& usage = cpu.usage;
                    const std::vector<ui::KeyValue> rows = {
                        {"Load average", load, t.text},
                        {"Average clock", cpu.averageFrequencyMhz > 0.0 ? ui::formatValue(cpu.averageFrequencyMhz, ui::Unit::Megahertz) : "N/A", t.text},
                        {"Temperature", cpu.temperatureAvailable ? ui::formatValue(cpu.temperatureC, ui::Unit::Celsius) : "N/A", cpu.temperatureAvailable && cpu.temperatureC >= m_services.config.warningTempC ? t.warn : t.text},
                        {"Context switches", cpu.contextSwitchesAvailable ? utils::formatCount(cpu.contextSwitchRate) + "/s" : "N/A", t.text},
                        {"Pressure 10 s / 60 s", pressure, cpu.pressure.someAvg10 >= 20.0 ? t.warn : t.text},
                        {"User + nice", utils::formatPercent(usage.user + usage.nice), t.textDim},
                        {"System + interrupts", utils::formatPercent(usage.system + usage.irq + usage.softirq), t.textDim},
                    };
                    ui::keyValueCard(ctx, rect, "Now", rows);
                    if (ctx.hovered(ui::Rect{rect.x, rect.y + 42.0F + 4.0F * ui::kKeyValueRowHeight, rect.w, ui::kKeyValueRowHeight}))
                    {
                        ctx.setTooltip("Share of time when a task was ready but had to wait for a CPU");
                    }
                }

                ProcessTable m_processes;
                ui::ScrollState m_scroll;
        };
    }

    std::unique_ptr<Page> makeCpuPage(Services& services)
    {
        return std::make_unique<CpuPage>(services);
    }
}
