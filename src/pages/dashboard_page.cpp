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
        constexpr float kVolumeRow = 34.0F;

        std::string celsius(double value)
        {
            return ui::formatValue(value, ui::Unit::Celsius);
        }

        class DashboardPage final : public Page
        {
            public:
                using Page::Page;
                const char* id() const override { return "dashboard"; }
                const char* title() const override { return "Dashboard"; }
                bool hasCharts() const override { return true; }

                ui::TextParts summary(const ui::Theme& t) const override
                {
                    const auto os = m_services.facts.os();
                    if (os == nullptr)
                    {
                        return {};
                    }
                    return {{os->hostname, t.textDim}, {os->distro, t.textDim}};
                }

                void render(ui::UiContext& ctx, const ui::Rect& rect) override
                {
                    const auto snapshot = m_services.state.system.latest();
                    m_services.facts.refreshDisksAfter(std::chrono::seconds(15));
                    const int columns = rect.w >= 880.0F ? 3 : 2;
                    const int cardRows = 6 / columns;
                    const int panelRows = columns == 3 ? 1 : 2;
                    constexpr float kMinCard = 158.0F;
                    constexpr float kMinPanel = 226.0F;
                    constexpr float kStrip = 62.0F;
                    const float minimum = static_cast<float>(cardRows) * (kMinCard + kGap) + static_cast<float>(panelRows) * (kMinPanel + kGap) + kStrip;
                    const float width = ctx.beginScroll(rect, minimum, m_scroll);
                    // spare height goes to the charts and the lists alike
                    const float spare = std::max(0.0F, rect.h - minimum) / static_cast<float>(cardRows + panelRows);
                    const float cardH = kMinCard + std::min(spare, 90.0F);
                    const float panelH = std::max(kMinPanel, (std::max(rect.h, minimum) - static_cast<float>(cardRows) * (cardH + kGap) - static_cast<float>(panelRows) * kGap - kStrip) / static_cast<float>(panelRows));
                    const float w = (width - kGap * static_cast<float>(columns - 1)) / static_cast<float>(columns);
                    const float top = rect.y - m_scroll.offset;
                    const auto cell = [&](int index)
                    {
                        const auto row = static_cast<float>(index / columns);
                        const auto column = static_cast<float>(index % columns);
                        return ui::Rect{rect.x + column * (w + kGap), top + row * (cardH + kGap), w, cardH};
                    };
                    cpuCard(ctx, cell(0), *snapshot);
                    memoryCard(ctx, cell(1), *snapshot);
                    gpuCard(ctx, cell(2), *snapshot);
                    networkCard(ctx, cell(3), *snapshot);
                    diskCard(ctx, cell(4), *snapshot);
                    storageCard(ctx, cell(5));

                    const float panels = top + static_cast<float>(cardRows) * (cardH + kGap);
                    const auto panel = [&](int index)
                    {
                        const auto row = static_cast<float>(index / columns);
                        const auto column = static_cast<float>(index % columns);
                        const float span = columns == 2 && index == 2 ? width : w;
                        return ui::Rect{rect.x + column * (w + kGap), panels + row * (panelH + kGap), span, panelH};
                    };
                    topProcesses(ctx, panel(0), *snapshot, true);
                    topProcesses(ctx, panel(1), *snapshot, false);
                    temperaturesPanel(ctx, panel(2));
                    systemStrip(ctx, ui::Rect{rect.x, panels + static_cast<float>(panelRows) * (panelH + kGap), width, kStrip}, *snapshot);
                    ctx.endScroll();
                }

            private:
                ui::ChartOptions chartOptions(ui::Unit unit) const
                {
                    ui::ChartOptions options;
                    options.unit = unit;
                    options.windowSec = m_services.windowSeconds();
                    if (unit == ui::Unit::Percent)
                    {
                        options.fixedMin = 0.0;
                        options.fixedMax = 100.0;
                    }
                    else
                    {
                        options.fixedMin = 0.0;
                        options.minSpan = 100.0 * 1024.0;
                    }
                    return options;
                }

                std::function<void()> link(const char* page) const
                {
                    return [navigate = m_services.navigate, page] { navigate(page); };
                }

                void cpuCard(ui::UiContext& ctx, const ui::Rect& rect, const SystemSnapshot& snapshot) const
                {
                    const auto& t = ctx.theme;
                    const auto& cpu = *snapshot.cpu;
                    ui::MetricCard card;
                    card.title = "CPU";
                    card.value = cpu.usage.valid ? utils::formatPercent(cpu.usage.total) : "N/A";
                    if (cpu.temperatureAvailable)
                    {
                        card.badge = celsius(cpu.temperatureC);
                        card.badgeColor = cpu.temperatureC >= m_services.config.warningTempC ? t.warn : t.textDim;
                    }
                    char load[96];
                    std::snprintf(load, sizeof(load), "Load %.2f  %.2f  %.2f", cpu.loadAverage[0], cpu.loadAverage[1], cpu.loadAverage[2]);
                    std::string detail = load;
                    if (cpu.averageFrequencyMhz > 0.0)
                    {
                        detail += "   " + ui::formatValue(cpu.averageFrequencyMhz, ui::Unit::Megahertz);
                    }
                    card.details = {detail};
                    card.series = {{"CPU", t.cpu, m_services.history("cpu.total")}};
                    card.chart = chartOptions(ui::Unit::Percent);
                    card.onOpen = link("cpu");
                    ui::metricCard(ctx, rect, card);
                }

                void memoryCard(ui::UiContext& ctx, const ui::Rect& rect, const SystemSnapshot& snapshot) const
                {
                    const auto& t = ctx.theme;
                    const auto& memory = *snapshot.memory;
                    ui::MetricCard card;
                    card.title = "Memory";
                    card.value = memory.available ? utils::formatPercent(memory.usedPercent) : "N/A";
                    std::string detail = utils::formatBytes(memory.usedKb * 1024U) + " of " + utils::formatBytes(memory.totalKb * 1024U);
                    if (memory.swapTotalKb > 0)
                    {
                        detail += "   swap " + utils::formatPercent(memory.swapUsedPercent, 0);
                    }
                    card.details = {memory.available ? detail : ""};
                    card.series = {{"Memory", t.memory, m_services.history("memory.used")}};
                    card.chart = chartOptions(ui::Unit::Percent);
                    card.onOpen = link("memory");
                    ui::metricCard(ctx, rect, card);
                }

                void gpuCard(ui::UiContext& ctx, const ui::Rect& rect, const SystemSnapshot& snapshot) const
                {
                    const auto& t = ctx.theme;
                    ui::MetricCard card;
                    card.title = "GPU";
                    card.onOpen = link("gpu");
                    const auto& devices = snapshot.gpu->devices;
                    if (devices.empty())
                    {
                        card.value = "N/A";
                        card.details = {"No supported graphics card"};
                        ui::metricCard(ctx, rect, card);
                        return;
                    }
                    // the busiest one represents the others
                    const auto& gpu = *std::max_element(devices.begin(), devices.end(), [](const auto& a, const auto& b) { return a.utilizationPercent.value_or(-1.0) < b.utilizationPercent.value_or(-1.0); });
                    card.title = "GPU  " + gpu.name;
                    if (gpu.sleeping)
                    {
                        card.value = "Asleep";
                        card.details = {"Powered down to save energy"};
                    }
                    else
                    {
                        card.value = gpu.utilizationPercent.has_value() ? utils::formatPercent(*gpu.utilizationPercent) : "N/A";
                        std::string detail;
                        if (gpu.memoryUsedMb.has_value() && gpu.memoryTotalMb.has_value())
                        {
                            detail = utils::formatBytes(static_cast<std::uint64_t>(*gpu.memoryUsedMb * 1048576.0)) + " of " + utils::formatBytes(static_cast<std::uint64_t>(*gpu.memoryTotalMb * 1048576.0));
                        }
                        if (gpu.powerW.has_value())
                        {
                            char power[32];
                            std::snprintf(power, sizeof(power), "%s%.0f W", detail.empty() ? "" : "   ", *gpu.powerW);
                            detail += power;
                        }
                        card.details = {detail};
                    }
                    if (gpu.temperatureC.has_value())
                    {
                        card.badge = celsius(*gpu.temperatureC);
                        card.badgeColor = *gpu.temperatureC >= m_services.config.warningTempC ? t.warn : t.textDim;
                    }
                    card.series = {{"GPU", t.gpu, m_services.history("gpu" + std::to_string(gpu.index) + ".utilization")}};
                    card.chart = chartOptions(ui::Unit::Percent);
                    ui::metricCard(ctx, rect, card);
                }

                void networkCard(ui::UiContext& ctx, const ui::Rect& rect, const SystemSnapshot& snapshot) const
                {
                    const auto& t = ctx.theme;
                    double rx = 0.0;
                    double tx = 0.0;
                    std::string names;
                    for (const auto& interface : snapshot.network->interfaces)
                    {
                        if (interface.loopback || interface.virtualDevice)
                        {
                            continue;
                        }
                        rx += interface.rxRate;
                        tx += interface.txRate;
                        if (interface.up)
                        {
                            names += (names.empty() ? "" : ", ") + interface.name;
                        }
                    }
                    rateCard(ctx, rect, "Network", rx, tx, {"\xE2\x86\x93 ", "\xE2\x86\x91 "}, names.empty() ? "No active interface" : names,
                        {{"Download", t.read, m_services.history("network.rx")}, {"Upload", t.write, m_services.history("network.tx"), false}}, link("network"));
                }

                void diskCard(ui::UiContext& ctx, const ui::Rect& rect, const SystemSnapshot& snapshot) const
                {
                    const auto& t = ctx.theme;
                    double read = 0.0;
                    double write = 0.0;
                    double iops = 0.0;
                    for (const auto& disk : snapshot.disk->devices)
                    {
                        read += disk.readRate;
                        write += disk.writeRate;
                        iops += disk.readIops + disk.writeIops;
                    }
                    rateCard(ctx, rect, "Disk I/O", read, write, {"R ", "W "}, utils::formatCount(iops) + " IOPS", {{"Read", t.read, m_services.history("disk.read")}, {"Write", t.write, m_services.history("disk.write"), false}}, link("disks"));
                }

                void rateCard(ui::UiContext& ctx, const ui::Rect& rect, const char* name, double in, double out, const std::pair<const char*, const char*>& marks, const std::string& detail,
                    std::vector<ui::ChartSeries> series, std::function<void()> open) const
                {
                    const auto& t = ctx.theme;
                    ui::linkPanel(ctx, rect, name, open);
                    // two values of equal importance next to each other
                    const float half = (rect.w - 36.0F) / 2.0F;
                    const auto value = [&](float x, const char* mark, double rate, const ui::Color& color)
                    {
                        ctx.r.drawText(mark, x, rect.y + 38.0F, color, 15.0F);
                        const float offset = ctx.r.textWidth(mark, 15.0F);
                        const std::string text = utils::formatRate(rate);
                        const float size = ctx.r.textWidth(text, 20.0F) > half - offset - 6.0F ? 13.0F : 20.0F;
                        ctx.r.drawText(ui::fitText(ctx.r, text, half - offset - 4.0F, size), x + offset, rect.y + (size > 15.0F ? 35.0F : 39.0F), t.text, size);
                    };
                    value(rect.x + 18.0F, marks.first, in, t.read);
                    value(rect.x + 18.0F + half, marks.second, out, t.write);
                    ctx.r.drawText(ui::fitText(ctx.r, detail, rect.w - 36.0F, 11.0F), rect.x + 18.0F, rect.y + 68.0F, t.textDim, 11.0F);
                    const float y = rect.y + 90.0F;
                    ui::ChartOptions options = chartOptions(ui::Unit::BytesPerSecond);
                    options.compact = true;
                    ui::drawTimeSeriesChart(ctx, ui::Rect{rect.x + 1.0F, y, rect.w - 2.0F, rect.bottom() - y - 6.0F}, series, options);
                }

                void storageCard(ui::UiContext& ctx, const ui::Rect& rect) const
                {
                    const auto& t = ctx.theme;
                    ui::linkPanel(ctx, rect, "Storage", link("disks"));
                    const auto disks = m_services.facts.disks();
                    const ui::Rect body{rect.x + 18.0F, rect.y + 40.0F, rect.w - 36.0F, rect.h - 48.0F};
                    if (disks == nullptr)
                    {
                        ui::drawMessage(ctx.r, body, "Reading disks\xE2\x80\xA6", {}, t);
                        return;
                    }
                    std::vector<const storage::Volume*> volumes;
                    for (const auto& disk : *disks)
                    {
                        for (const auto& volume : disk.volumes)
                        {
                            if (volume.totalBytes > 0 && !volume.mountpoints.empty())
                            {
                                volumes.push_back(&volume);
                            }
                        }
                    }
                    if (volumes.empty())
                    {
                        ui::drawMessage(ctx.r, body, "No mounted disks", {}, t);
                        return;
                    }
                    // small boot partitions are the least interesting
                    std::stable_sort(volumes.begin(), volumes.end(), [](const auto* a, const auto* b) { return a->totalBytes > b->totalBytes; });
                    const auto capacity = static_cast<std::size_t>(std::max(1.0F, body.h / kVolumeRow));
                    float y = body.y;
                    for (std::size_t i = 0; i < std::min(capacity, volumes.size()); ++i)
                    {
                        const auto& volume = *volumes[i];
                        const double percent = static_cast<double>(volume.usedBytes) / static_cast<double>(volume.totalBytes) * 100.0;
                        const std::string usage = utils::formatBytes(volume.availableBytes) + " free";
                        ui::drawTextRight(ctx.r, body.right(), y, usage, t.textDim, 11.0F);
                        ctx.r.drawText(ui::fitPath(ctx.r, volume.mountpoints.front(), body.w - ctx.r.textWidth(usage, 11.0F) - 12.0F, 12.0F), body.x, y, t.text, 12.0F);
                        ui::drawBar(ctx.r, ui::Rect{body.x, y + 20.0F, body.w, 5.0F}, percent / 100.0, ui::usageColor(percent, t.accent, t), t);
                        if (ctx.hovered(ui::Rect{body.x, y, body.w, kVolumeRow}))
                        {
                            ctx.setTooltip(volume.name + "  " + utils::formatBytes(volume.usedBytes) + " of " + utils::formatBytes(volume.totalBytes) + "  (" + utils::formatPercent(percent) + ")");
                        }
                        y += kVolumeRow;
                    }
                }

                void topProcesses(ui::UiContext& ctx, const ui::Rect& rect, const SystemSnapshot& snapshot, bool byCpu) const
                {
                    const auto& t = ctx.theme;
                    ui::linkPanel(ctx, rect, byCpu ? "Top processes by CPU" : "Top processes by memory", link(byCpu ? "cpu" : "memory"));
                    const ui::Rect body{rect.x + 18.0F, rect.y + 40.0F, rect.w - 36.0F, rect.h - 48.0F};
                    const auto& processes = snapshot.processes->processes;
                    if (processes.empty())
                    {
                        ui::drawMessage(ctx.r, body, "Reading processes\xE2\x80\xA6", {}, t);
                        return;
                    }
                    constexpr float kRow = 25.0F;
                    std::vector<const models::ProcessInfo*> top;
                    top.reserve(processes.size());
                    for (const auto& process : processes)
                    {
                        top.push_back(&process);
                    }
                    const auto count = std::min(top.size(), static_cast<std::size_t>(std::clamp(body.h / kRow, 1.0F, 20.0F)));
                    std::partial_sort(top.begin(), top.begin() + static_cast<std::ptrdiff_t>(count), top.end(), [byCpu](const auto* a, const auto* b)
                    {
                        if (byCpu && a->cpuPercent != b->cpuPercent)
                        {
                            return a->cpuPercent > b->cpuPercent;
                        }
                        return a->rssKb != b->rssKb ? a->rssKb > b->rssKb : a->pid < b->pid;
                    });
                    const double largest = std::max(1.0, byCpu ? top.front()->cpuPercent : static_cast<double>(top.front()->rssKb));
                    float y = body.y;
                    for (std::size_t i = 0; i < count; ++i)
                    {
                        const auto& process = *top[i];
                        const double amount = byCpu ? process.cpuPercent : static_cast<double>(process.rssKb);
                        const std::string value = byCpu ? utils::formatPercent(process.cpuPercent) : utils::formatBytes(process.rssKb * 1024U);
                        const float bar = (body.w + 12.0F) * static_cast<float>(std::clamp(amount / largest, 0.0, 1.0));
                        ctx.r.fillRoundRect(ui::Rect{body.x - 6.0F, y + 2.0F, bar, kRow - 4.0F}, 4.0F, ui::withAlpha(byCpu ? t.cpu : t.memory, 28));
                        const float textY = y + (kRow - ctx.r.textHeight(12.0F)) / 2.0F;
                        ui::drawTextRight(ctx.r, body.right(), textY, value, t.text, 12.0F);
                        const std::string& name = process.app.empty() ? process.command : process.app;
                        const std::string fitted = ui::fitText(ctx.r, name, body.w - ctx.r.textWidth(value, 12.0F) - 70.0F, 12.0F);
                        ctx.r.drawText(fitted, body.x, textY, t.text, 12.0F);
                        ctx.r.drawText(std::to_string(process.pid), body.x + ctx.r.textWidth(fitted, 12.0F) + 8.0F, textY + 1.0F, t.textFaint, 11.0F);
                        y += kRow;
                    }
                }

                void temperaturesPanel(ui::UiContext& ctx, const ui::Rect& rect) const
                {
                    const auto& t = ctx.theme;
                    ui::linkPanel(ctx, rect, "Temperatures", link("temperatures"));
                    const ui::Rect body{rect.x + 18.0F, rect.y + 40.0F, rect.w - 36.0F, rect.h - 48.0F};
                    std::vector<std::shared_ptr<Sensor>> sensors;
                    for (const auto& sensor : m_services.sensors.all())
                    {
                        if (sensor->visible() && sensor->hasValue())
                        {
                            sensors.push_back(sensor);
                        }
                    }
                    if (sensors.empty())
                    {
                        ui::drawMessage(ctx.r, body, "No sensors found", {}, t);
                        return;
                    }
                    // rows get a little closer before any sensor is left out
                    const float row = std::clamp(body.h / static_cast<float>(sensors.size()), 20.0F, 26.0F);
                    const auto count = std::min(sensors.size(), static_cast<std::size_t>(std::max(1.0F, body.h / row + 0.01F)));
                    float y = body.y;
                    for (std::size_t i = 0; i < count; ++i)
                    {
                        const auto& sensor = *sensors[i];
                        const auto status = sensor.status();
                        ui::Color color = t.text;
                        if (status != SensorStatus::Normal)
                        {
                            color = status == SensorStatus::Critical ? t.crit : (status == SensorStatus::Warning ? t.warn : t.textFaint);
                        }
                        const std::string value = !sensor.available() ? "N/A" : ui::formatValue(sensor.current(), sensor.isFan() ? ui::Unit::Rpm : ui::Unit::Celsius);
                        const float textY = y + (row - ctx.r.textHeight(12.0F)) / 2.0F;
                        ctx.r.fillCircle(body.x + 3.0F, y + row / 2.0F, 3.0F, sensor.isFan() ? t.accent : (status == SensorStatus::Normal ? t.good : color));
                        ui::drawTextRight(ctx.r, body.right(), textY, value, color, 12.0F);
                        ctx.r.drawText(ui::fitText(ctx.r, sensor.displayName(), body.w - ctx.r.textWidth(value, 12.0F) - 28.0F, 12.0F), body.x + 14.0F, textY, t.textDim, 12.0F);
                        y += row;
                    }
                }

                // a few facts in one line
                void systemStrip(ui::UiContext& ctx, const ui::Rect& rect, const SystemSnapshot& snapshot) const
                {
                    const auto& t = ctx.theme;
                    ui::drawPanel(ctx.r, rect, t, ctx.hovered(rect));
                    ctx.addHit(rect, [open = link("system")](const ui::MouseClick&) { open(); });
                    const auto& processes = snapshot.processes->processes;
                    unsigned long threads = 0;
                    for (const auto& process : processes)
                    {
                        threads += process.threads;
                    }
                    const auto os = m_services.facts.os();
                    std::vector<std::pair<const char*, std::string>> facts = {
                        {"Uptime", utils::formatUptime(snapshot.uptimeSeconds)},
                        {"Processes", std::to_string(processes.size())},
                        {"Threads", std::to_string(threads)},
                        {"Kernel", os != nullptr ? os->kernel : "N/A"},
                        {"Desktop", os != nullptr && !os->desktop.empty() ? os->desktop + (os->session.empty() ? "" : ", " + os->session) : "N/A"},
                    };
                    const float w = (rect.w - 36.0F) / static_cast<float>(facts.size());
                    for (std::size_t i = 0; i < facts.size(); ++i)
                    {
                        const float x = rect.x + 18.0F + static_cast<float>(i) * w;
                        ctx.r.drawText(facts[i].first, x, rect.y + 13.0F, t.textFaint, 11.0F);
                        ctx.r.drawText(ui::fitText(ctx.r, facts[i].second, w - 12.0F, 13.0F), x, rect.y + 31.0F, t.text, 13.0F);
                    }
                }

                ui::ScrollState m_scroll;
        };
    }

    std::unique_ptr<Page> makeDashboardPage(Services& services)
    {
        return std::make_unique<DashboardPage>(services);
    }
}
