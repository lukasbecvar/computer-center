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

        std::string kilobytes(std::uint64_t value)
        {
            return utils::formatBytes(value * 1024U);
        }

        class MemoryPage final : public Page
        {
            public:
                explicit MemoryPage(Services& services): Page(services), m_processes(services, ProcessTable::Column::Resident) {}
                const char* id() const override { return "memory"; }
                const char* title() const override { return "Memory"; }
                bool hasCharts() const override { return true; }
                bool onEvent(const SDL_Event& event) override { return m_processes.onEvent(event); }
                void onHide() override { m_processes.blur(); }

                ui::TextParts summary(const ui::Theme& t) const override
                {
                    const auto memory = m_services.state.system.latest()->memory;
                    return memory->available ? ui::TextParts{{kilobytes(memory->totalKb), t.textDim}} : ui::TextParts{};
                }

                void render(ui::UiContext& ctx, const ui::Rect& rect) override
                {
                    const auto& t = ctx.theme;
                    const auto snapshot = m_services.state.system.latest();
                    const auto& memory = *snapshot->memory;
                    constexpr float kComposition = 116.0F;
                    constexpr float kChart = 236.0F;
                    constexpr float kMinTable = 320.0F;
                    constexpr float kFixed = kComposition + kChart + 2.0F * kGap;
                    const float width = ctx.beginScroll(rect, kFixed + kMinTable, m_scroll);
                    float y = rect.y - m_scroll.offset;

                    const ui::Rect composition{rect.x, y, width, kComposition};
                    ui::drawPanel(ctx.r, composition, t);
                    ctx.r.drawText("What uses the memory", composition.x + 18.0F, composition.y + 15.0F, t.text, 13.0F);
                    ui::drawTextRight(ctx.r, composition.right() - 18.0F, composition.y + 15.0F, kilobytes(memory.availableKb) + " available", t.textDim, 13.0F);
                    const std::uint64_t programs = memory.programsKb();
                    const std::vector<ui::StackSegment> segments = {
                        {"Programs", static_cast<double>(programs), t.memory, kilobytes(programs)},
                        {"Buffers", static_cast<double>(memory.buffersKb), t.warn, kilobytes(memory.buffersKb)},
                        {"Cache", static_cast<double>(memory.cacheKb()), t.accent, kilobytes(memory.cacheKb())},
                        {"Free", static_cast<double>(memory.freeKb), t.track, kilobytes(memory.freeKb)},
                    };
                    ui::stackedBar(ctx, ui::Rect{composition.x + 18.0F, composition.y + 44.0F, composition.w - 36.0F, 22.0F}, segments, static_cast<double>(memory.totalKb));
                    ui::stackedLegend(ctx, ui::Rect{composition.x + 18.0F, composition.y + 80.0F, composition.w - 36.0F, 24.0F}, segments);
                    y += kComposition + kGap;

                    const bool side = width >= 760.0F;
                    const float factsW = side ? 270.0F : 0.0F;
                    chart(ctx, ui::Rect{rect.x, y, width - (side ? factsW + kGap : 0.0F), kChart}, memory);
                    if (side)
                    {
                        facts(ctx, ui::Rect{rect.x + width - factsW, y, factsW, kChart}, memory);
                    }
                    y += kChart + kGap;
                    m_processes.render(ctx, ui::Rect{rect.x, y, width, std::max(kMinTable, rect.h - kFixed)});
                    ctx.endScroll();
                }

            private:
                void chart(ui::UiContext& ctx, const ui::Rect& rect, const models::MemorySnapshot& memory) const
                {
                    const auto& t = ctx.theme;
                    ui::drawPanel(ctx.r, rect, t);
                    ctx.r.drawText(memory.available ? utils::formatPercent(memory.usedPercent) : "N/A", rect.x + 18.0F, rect.y + 13.0F, t.text, 22.0F);
                    std::vector<ui::ChartSeries> series = {{"RAM", t.memory, m_services.history("memory.used")}};
                    if (memory.swapTotalKb > 0)
                    {
                        series.push_back({"Swap", t.warn, m_services.history("memory.swap"), false});
                    }
                    ui::drawLegend(ctx.r, rect.x + 110.0F, rect.y + 20.0F, series, ui::Unit::Percent, t);
                    ui::ChartOptions options;
                    options.windowSec = m_services.windowSeconds();
                    options.fixedMin = 0.0;
                    options.fixedMax = 100.0;
                    ui::drawTimeSeriesChart(ctx, ui::Rect{rect.x + 10.0F, rect.y + 48.0F, rect.w - 24.0F, rect.h - 58.0F}, series, options);
                }

                void facts(ui::UiContext& ctx, const ui::Rect& rect, const models::MemorySnapshot& memory) const
                {
                    const auto& t = ctx.theme;
                    const auto pressure = [](bool available, double ten, double sixty)
                    {
                        char text[64];
                        std::snprintf(text, sizeof(text), "%.1f%%  %.1f%%", ten, sixty);
                        return available ? std::string(text) : std::string("N/A");
                    };
                    const auto& psi = memory.pressure;
                    const std::uint64_t swapUsed = memory.swapTotalKb - std::min(memory.swapTotalKb, memory.swapFreeKb);
                    const std::vector<ui::KeyValue> rows = {
                        {"Used", kilobytes(memory.usedKb), t.text},
                        {"Available", kilobytes(memory.availableKb), t.text},
                        {"Swap", memory.swapTotalKb > 0 ? kilobytes(swapUsed) + " of " + kilobytes(memory.swapTotalKb) : "Off", t.text},
                        {"Active / inactive", kilobytes(memory.activeKb) + " / " + kilobytes(memory.inactiveKb), t.textDim},
                        {"Some waiting 10 / 60 s", pressure(psi.available, psi.someAvg10, psi.someAvg60), psi.someAvg10 >= 10.0 ? t.warn : t.text},
                        {"All waiting 10 / 60 s", pressure(psi.fullAvailable, psi.fullAvg10, psi.fullAvg60), psi.fullAvg10 >= 5.0 ? t.crit : t.text},
                    };
                    ui::keyValueCard(ctx, rect, "Now", rows);
                    if (ctx.hovered(ui::Rect{rect.x, rect.y + 42.0F + 4.0F * ui::kKeyValueRowHeight, rect.w, 2.0F * ui::kKeyValueRowHeight}))
                    {
                        ctx.setTooltip("Share of time when tasks were stalled because memory ran short");
                    }
                }

                ProcessTable m_processes;
                ui::ScrollState m_scroll;
        };
    }

    std::unique_ptr<Page> makeMemoryPage(Services& services)
    {
        return std::make_unique<MemoryPage>(services);
    }
}
