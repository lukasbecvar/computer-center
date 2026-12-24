#include "pages/disks/tab.hpp"
#include "ui/chart.hpp"
#include "utils/format.hpp"
#include <algorithm>

namespace computer_center::pages
{
    namespace
    {
        constexpr float kGap = 14.0F;
        constexpr float kHeader = 150.0F;
        constexpr float kRow = 46.0F;

        class OverviewTab final : public DiskTab
        {
            public:
                using DiskTab::DiskTab;

                void render(ui::UiContext& ctx, const ui::Rect& rect) override
                {
                    const auto disks = m_services.facts.disks();
                    if (disks == nullptr || disks->empty())
                    {
                        ui::drawMessage(ctx.r, rect, disks == nullptr ? "Reading disks\xE2\x80\xA6" : "No physical disks found", {}, ctx.theme);
                        return;
                    }
                    const auto height = [](const storage::Disk& disk) { return kHeader + static_cast<float>(std::max<std::size_t>(1, disk.volumes.size())) * kRow + 10.0F; };
                    float content = -kGap;
                    for (const auto& disk : *disks)
                    {
                        content += height(disk) + kGap;
                    }
                    const float width = ctx.beginScroll(rect, content, m_scroll);
                    const auto snapshot = m_services.state.system.latest()->disk;
                    float y = rect.y - m_scroll.offset;
                    for (const auto& disk : *disks)
                    {
                        const ui::Rect card{rect.x, y, width, height(disk)};
                        if (!card.intersect(rect).empty())
                        {
                            const auto live = std::find_if(snapshot->devices.begin(), snapshot->devices.end(), [&disk](const auto& device) { return device.name == disk.name; });
                            renderDisk(ctx, card, disk, live != snapshot->devices.end() ? &*live : nullptr);
                        }
                        y += card.h + kGap;
                    }
                    ctx.endScroll();
                }

            private:
                void renderDisk(ui::UiContext& ctx, const ui::Rect& rect, const storage::Disk& disk, const models::DiskDevice* live) const
                {
                    ui::Renderer& r = ctx.r;
                    const auto& t = ctx.theme;
                    ui::drawPanel(r, rect, t);
                    const float x = rect.x + 18.0F;
                    const float leftW = std::min(rect.w * 0.5F, 460.0F);
                    r.drawText(ui::fitText(r, disk.model.empty() ? disk.name : disk.model, leftW - 30.0F, 15.0F), x, rect.y + 14.0F, t.text, 15.0F);
                    const ui::TextParts facts = {{"/dev/" + disk.name, t.textDim}, {storage::diskKind(disk), t.textDim}, {utils::formatBytes(disk.sizeBytes), t.textDim}};
                    ui::drawMetaLine(r, x, rect.y + 50.0F, facts, t.textFaint, 12.0F);

                    const auto fact = [&](float fx, const char* label, const std::string& value, const ui::Color& color)
                    {
                        r.drawText(label, fx, rect.y + 72.0F, t.textFaint, 11.0F);
                        r.drawText(value, fx, rect.y + 90.0F, color, 13.0F);
                    };
                    const float step = (leftW - 18.0F) / 4.0F;
                    fact(x, "Read", live != nullptr ? utils::formatRate(live->readRate) : "N/A", t.read);
                    fact(x + step, "Write", live != nullptr ? utils::formatRate(live->writeRate) : "N/A", t.write);
                    fact(x + step * 2.0F, "IOPS", live != nullptr ? utils::formatCount(live->readIops) + " / " + utils::formatCount(live->writeIops) : "N/A", t.text);
                    fact(x + step * 3.0F, "Busy", live != nullptr && live->busyAvailable ? utils::formatPercent(live->busyPercent, 0) : "N/A", t.text);
                    if (live != nullptr && live->busyAvailable)
                    {
                        ui::drawBar(r, ui::Rect{x, rect.y + 118.0F, leftW - 36.0F, 4.0F}, live->busyPercent / 100.0, t.accent, t);
                    }

                    const std::vector<ui::ChartSeries> series = {
                        {"Read", t.read, m_services.history("disk." + disk.name + ".read")},
                        {"Write", t.write, m_services.history("disk." + disk.name + ".write"), false},
                    };
                    ui::ChartOptions options;
                    options.unit = ui::Unit::BytesPerSecond;
                    options.windowSec = m_services.windowSeconds();
                    options.fixedMin = 0.0;
                    options.minSpan = 100.0 * 1024.0;
                    ui::drawTimeSeriesChart(ctx, ui::Rect{rect.x + leftW, rect.y + 12.0F, rect.w - leftW - 14.0F, kHeader - 22.0F}, series, options);

                    float y = rect.y + kHeader;
                    if (disk.volumes.empty())
                    {
                        r.fillRect(ui::Rect{x, y, rect.w - 36.0F, 1.0F}, t.borderSoft);
                        r.drawText("No partitions", x, y + 15.0F, t.textFaint, 12.0F);
                    }
                    for (const auto& volume : disk.volumes)
                    {
                        r.fillRect(ui::Rect{x, y, rect.w - 36.0F, 1.0F}, t.borderSoft);
                        renderVolume(ctx, ui::Rect{x, y, rect.w - 36.0F, kRow}, volume);
                        y += kRow;
                    }
                }

                void renderVolume(ui::UiContext& ctx, const ui::Rect& row, const storage::Volume& volume) const
                {
                    ui::Renderer& r = ctx.r;
                    const auto& t = ctx.theme;
                    const float indent = static_cast<float>(volume.depth) * 16.0F;
                    const float nameW = row.w * 0.24F;
                    const bool mounted = !volume.mountpoints.empty();
                    r.drawText(ui::fitText(r, volume.name, nameW - indent - 10.0F, 12.0F), row.x + indent, row.y + 7.0F, t.text, 12.0F);
                    std::string kind = volume.filesystem.empty() ? "Unknown" : volume.filesystem;
                    if (volume.readOnly)
                    {
                        kind += ", read only";
                    }
                    if (!volume.label.empty())
                    {
                        kind += "  " + volume.label;
                    }
                    r.drawText(ui::fitText(r, kind, nameW - indent - 10.0F, 11.0F), row.x + indent, row.y + 24.0F, t.textFaint, 11.0F);

                    const float mountX = row.x + nameW;
                    const float mountW = row.w * 0.30F;
                    if (mounted)
                    {
                        const std::string more = volume.mountpoints.size() > 1 ? "+" + std::to_string(volume.mountpoints.size() - 1) + " more" : "";
                        r.drawText(ui::fitPath(r, volume.mountpoints.front(), mountW - 12.0F, 12.0F), mountX, row.y + (more.empty() ? 15.0F : 7.0F), t.text, 12.0F);
                        r.drawText(more, mountX, row.y + 24.0F, t.textFaint, 11.0F);
                        if (ctx.hovered(ui::Rect{mountX, row.y, mountW, row.h}))
                        {
                            std::string all;
                            for (std::size_t i = 0; i < std::min<std::size_t>(volume.mountpoints.size(), 12); ++i)
                            {
                                all += (i == 0 ? "" : "\n") + volume.mountpoints[i];
                            }
                            ctx.setTooltip(all);
                        }
                    }
                    else
                    {
                        r.drawText("Not mounted", mountX, row.y + 15.0F, t.textFaint, 12.0F);
                    }

                    const float usageX = mountX + mountW;
                    const float usageW = row.right() - usageX;
                    if (volume.totalBytes == 0)
                    {
                        ui::drawTextRight(r, row.right(), row.y + 15.0F, utils::formatBytes(volume.sizeBytes), t.textDim, 12.0F);
                        return;
                    }
                    const double percent = static_cast<double>(volume.usedBytes) / static_cast<double>(volume.totalBytes) * 100.0;
                    const std::string free = utils::formatBytes(volume.availableBytes) + " free";
                    ui::drawTextRight(r, row.right(), row.y + 8.0F, free, t.textDim, 11.0F);
                    const std::string usage = utils::formatBytes(volume.usedBytes) + " of " + utils::formatBytes(volume.totalBytes) + "  " + utils::formatPercent(percent, 0);
                    r.drawText(ui::fitText(r, usage, usageW - r.textWidth(free, 11.0F) - 12.0F, 11.0F), usageX, row.y + 8.0F, t.text, 11.0F);
                    ui::drawBar(r, ui::Rect{usageX, row.y + 28.0F, usageW, 6.0F}, percent / 100.0, ui::usageColor(percent, t.accent, t), t);
                }

                ui::ScrollState m_scroll;
        };
    }

    std::unique_ptr<DiskTab> makeDiskOverviewTab(Services& services)
    {
        return std::make_unique<OverviewTab>(services);
    }
}
