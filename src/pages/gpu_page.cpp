#include "pages/page.hpp"
#include "pages/services.hpp"
#include "ui/components.hpp"
#include "utils/format.hpp"
#include <algorithm>
#include <cstdio>

namespace computer_center::pages
{
    namespace
    {
        constexpr float kGap = 14.0F;

        std::string megabytes(double value)
        {
            return utils::formatBytes(static_cast<std::uint64_t>(value * 1048576.0));
        }

        class GpuPage final : public Page
        {
            public:
                using Page::Page;
                const char* id() const override { return "gpu"; }
                const char* title() const override { return "GPU"; }
                bool hasCharts() const override { return true; }

                ui::TextParts summary(const ui::Theme& t) const override
                {
                    const auto gpu = m_services.state.system.latest()->gpu;
                    if (gpu->devices.empty())
                    {
                        return {};
                    }
                    return {{gpu->devices[selected(*gpu)].name, t.textDim}};
                }

                void render(ui::UiContext& ctx, const ui::Rect& rect) override
                {
                    const auto& t = ctx.theme;
                    const auto snapshot = m_services.state.system.latest();
                    const auto& devices = snapshot->gpu->devices;
                    if (devices.empty())
                    {
                        ui::drawMessage(ctx.r, rect, snapshot->sequence == 0 ? "Reading graphics cards\xE2\x80\xA6" : "No supported graphics card", snapshot->sequence == 0 ? "" : "The driver does not report any load", t);
                        return;
                    }
                    ui::Rect area = rect;
                    if (devices.size() > 1)
                    {
                        std::vector<std::string> labels;
                        for (const auto& device : devices)
                        {
                            labels.push_back(ui::fitText(ctx.r, device.name, 200.0F, 12.0F));
                        }
                        ui::segmented(ctx, ui::Rect{rect.x, rect.y, std::min(rect.w, 220.0F * static_cast<float>(devices.size())), 32.0F}, labels, static_cast<int>(selected(*snapshot->gpu)), [this](int index) { m_selected = static_cast<std::size_t>(index); });
                        area.y += 32.0F + kGap;
                        area.h -= 32.0F + kGap;
                    }
                    const auto& gpu = devices[selected(*snapshot->gpu)];
                    constexpr float kLoad = 250.0F;
                    constexpr float kMinChart = 200.0F;
                    const float content = kLoad + kGap + kMinChart;
                    const float width = ctx.beginScroll(area, content, m_scroll);
                    const float y = area.y - m_scroll.offset;
                    const bool side = width >= 760.0F;
                    const float factsW = 270.0F;
                    loadChart(ctx, ui::Rect{area.x, y, width - (side ? factsW + kGap : 0.0F), kLoad}, gpu);
                    if (side)
                    {
                        ui::keyValueCard(ctx, ui::Rect{area.x + width - factsW, y, factsW, kLoad}, "Now", facts(gpu, t));
                    }
                    const float lower = y + kLoad + kGap;
                    const float h = std::clamp(area.h - kLoad - kGap, kMinChart, 320.0F);
                    const float w = (width - kGap) / 2.0F;
                    const auto value = [](const std::optional<double>& number, ui::Unit unit) { return number.has_value() ? ui::formatValue(*number, unit) : std::string("N/A"); };
                    valueChart(ctx, ui::Rect{area.x, lower, w, h}, "Temperature", value(gpu.temperatureC, ui::Unit::Celsius), key(gpu, "temperature"), ui::Unit::Celsius, 6.0, t.warn);
                    valueChart(ctx, ui::Rect{area.x + w + kGap, lower, w, h}, "Power", value(gpu.powerW, ui::Unit::Watt), key(gpu, "power"), ui::Unit::Watt, 10.0, t.accent);
                    ctx.endScroll();
                }

            private:
                std::size_t selected(const models::GpuSnapshot& gpu) const { return std::min(m_selected, gpu.devices.size() - 1); }
                static std::string key(const models::GpuInfo& gpu, const char* name) { return "gpu" + std::to_string(gpu.index) + "." + name; }

                void loadChart(ui::UiContext& ctx, const ui::Rect& rect, const models::GpuInfo& gpu) const
                {
                    const auto& t = ctx.theme;
                    ui::drawPanel(ctx.r, rect, t);
                    const std::string value = gpu.sleeping ? "Asleep" : (gpu.utilizationPercent.has_value() ? utils::formatPercent(*gpu.utilizationPercent) : "N/A");
                    ctx.r.drawText(value, rect.x + 18.0F, rect.y + 13.0F, t.text, 22.0F);
                    const std::vector<ui::ChartSeries> series = {
                        {"Load", t.gpu, m_services.history(key(gpu, "utilization"))},
                        {"Memory", t.memory, m_services.history(key(gpu, "memory")), false},
                    };
                    ui::drawLegend(ctx.r, rect.x + 110.0F, rect.y + 20.0F, series, ui::Unit::Percent, t);
                    ui::ChartOptions options;
                    options.windowSec = m_services.windowSeconds();
                    options.fixedMin = 0.0;
                    options.fixedMax = 100.0;
                    ui::drawTimeSeriesChart(ctx, ui::Rect{rect.x + 10.0F, rect.y + 48.0F, rect.w - 24.0F, rect.h - 58.0F}, series, options);
                }

                void valueChart(ui::UiContext& ctx, const ui::Rect& rect, const char* name, const std::string& value, const std::string& key, ui::Unit unit, double minSpan, const ui::Color& color) const
                {
                    const auto& t = ctx.theme;
                    ui::drawPanel(ctx.r, rect, t);
                    ctx.r.drawText(name, rect.x + 18.0F, rect.y + 15.0F, t.text, 13.0F);
                    ui::drawTextRight(ctx.r, rect.right() - 18.0F, rect.y + 13.0F, value, t.text, 15.0F);
                    ui::ChartOptions options;
                    options.unit = unit;
                    options.windowSec = m_services.windowSeconds();
                    options.minSpan = minSpan;
                    ui::drawTimeSeriesChart(ctx, ui::Rect{rect.x + 10.0F, rect.y + 42.0F, rect.w - 24.0F, rect.h - 52.0F}, {{name, color, m_services.history(key)}}, options);
                }

                std::vector<ui::KeyValue> facts(const models::GpuInfo& gpu, const ui::Theme& t) const
                {
                    const auto row = [&t](const char* name, const std::string& value, const ui::Color& color) -> ui::KeyValue { return {name, value.empty() ? "N/A" : value, value.empty() ? t.textFaint : color}; };
                    const bool hot = gpu.temperatureC.value_or(0.0) >= m_services.config.warningTempC;
                    std::string power;
                    if (gpu.powerW.has_value())
                    {
                        power = ui::formatValue(*gpu.powerW, ui::Unit::Watt) + (gpu.powerLimitW.has_value() ? " of " + ui::formatValue(*gpu.powerLimitW, ui::Unit::Watt) : "");
                    }
                    return {
                        row("Temperature", gpu.temperatureC.has_value() ? ui::formatValue(*gpu.temperatureC, ui::Unit::Celsius) : "", hot ? t.warn : t.text),
                        row("Memory", gpu.memoryUsedMb.has_value() && gpu.memoryTotalMb.has_value() ? megabytes(*gpu.memoryUsedMb) + " of " + megabytes(*gpu.memoryTotalMb) : "", t.text),
                        row("Power", power, t.text),
                        row("Core clock", gpu.coreClockMhz.has_value() ? ui::formatValue(*gpu.coreClockMhz, ui::Unit::Megahertz) : "", t.text),
                        row("Memory clock", gpu.memoryClockMhz.has_value() ? ui::formatValue(*gpu.memoryClockMhz, ui::Unit::Megahertz) : "", t.text),
                        row("Driver", gpu.driverVersion, t.textDim),
                        row("Slot", gpu.pciId, t.textDim),
                    };
                }

                std::size_t m_selected = 0;
                ui::ScrollState m_scroll;
        };
    }

    std::unique_ptr<Page> makeGpuPage(Services& services)
    {
        return std::make_unique<GpuPage>(services);
    }
}
