#include "pages/disks/tab.hpp"
#include "platform/helper_client.hpp"
#include "platform/process.hpp"
#include "storage/smart.hpp"
#include "ui/data_table.hpp"
#include "ui/units.hpp"
#include "utils/format.hpp"
#include <algorithm>
#include <ctime>
#include <map>

namespace computer_center::pages
{
    namespace
    {
        constexpr float kGap = 14.0F;

        struct Entry
        {
            storage::SmartReport report;
            std::string loadedAt;
            std::string failure; // of a later attempt; the older report stays visible
        };

        class SmartTab final : public DiskTab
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
                    if (std::none_of(disks->begin(), disks->end(), [this](const auto& disk) { return disk.name == m_selected; }))
                    {
                        m_selected = disks->front().name;
                    }
                    const float listW = std::clamp(rect.w * 0.32F, 220.0F, 320.0F);
                    renderList(ctx, ui::Rect{rect.x, rect.y, listW, rect.h}, *disks);
                    const auto disk = std::find_if(disks->begin(), disks->end(), [this](const auto& item) { return item.name == m_selected; });
                    renderReport(ctx, ui::Rect{rect.x + listW + kGap, rect.y, rect.w - listW - kGap, rect.h}, *disk);
                }

            private:
                struct Shared
                {
                    AsyncValue<Entry> entry;
                    std::atomic<bool> busy{false};
                };

                std::shared_ptr<Shared>& shared(const std::string& disk)
                {
                    auto& item = m_reports[disk];
                    if (item == nullptr)
                    {
                        item = std::make_shared<Shared>();
                    }
                    return item;
                }

                void load(const std::string& disk)
                {
                    const auto target = shared(disk);
                    if (target->busy.exchange(true))
                    {
                        return;
                    }
                    m_services.privileged.post([target, disk, wake = m_services.wake, quitting = m_services.quitting]
                    {
                        const auto result = runHelper({"smart", disk}, quitting.get());
                        Entry entry;
                        if (result.ok)
                        {
                            entry.report = storage::parseSmartJson(result.output, result.exitCode);
                        }
                        else if (const auto old = target->entry.get(); old != nullptr && old->report.status == storage::SmartStatus::Ok)
                        {
                            entry = *old;
                            entry.failure = result.message;
                            target->entry.set(std::move(entry));
                            target->busy = false;
                            wake();
                            return;
                        }
                        else
                        {
                            entry.report.message = result.message;
                        }
                        const std::time_t now = std::time(nullptr);
                        std::tm local{};
                        char text[16];
                        if (::localtime_r(&now, &local) != nullptr && std::strftime(text, sizeof(text), "%H:%M:%S", &local) > 0)
                        {
                            entry.loadedAt = text;
                        }
                        target->entry.set(std::move(entry));
                        target->busy = false;
                        wake();
                    });
                }

                static std::pair<std::string, ui::Color> verdict(const storage::SmartReport& report, const ui::Theme& t)
                {
                    switch (report.status)
                    {
                        case storage::SmartStatus::Standby: return {"Asleep", t.textDim};
                        case storage::SmartStatus::Unsupported: return {"No SMART", t.textDim};
                        case storage::SmartStatus::Error: return {"Not read", t.warn};
                        case storage::SmartStatus::Ok: break;
                    }
                    if (report.passed == false)
                    {
                        return {"Failing", t.crit};
                    }
                    const bool attention = !report.warnings.empty() || std::any_of(report.attributes.begin(), report.attributes.end(), [](const auto& item) { return item.state != storage::AttributeState::Good; });
                    return attention ? std::pair<std::string, ui::Color>{"Attention", t.warn} : std::pair<std::string, ui::Color>{"Healthy", t.good};
                }

                void renderList(ui::UiContext& ctx, const ui::Rect& rect, const std::vector<storage::Disk>& disks)
                {
                    const auto& t = ctx.theme;
                    constexpr float kCard = 72.0F;
                    const float width = ctx.beginScroll(rect, static_cast<float>(disks.size()) * (kCard + 10.0F) - 10.0F, m_listScroll);
                    float y = rect.y - m_listScroll.offset;
                    for (const auto& disk : disks)
                    {
                        const ui::Rect card{rect.x, y, width, kCard};
                        const bool selected = disk.name == m_selected;
                        ui::drawPanel(ctx.r, card, t, selected || ctx.hovered(card));
                        ctx.r.drawText(ui::fitText(ctx.r, disk.model.empty() ? disk.name : disk.model, card.w - 32.0F, 13.0F), card.x + 16.0F, y + 11.0F, t.text, 13.0F);
                        ctx.r.drawText(ui::fitText(ctx.r, disk.name + "  " + storage::diskKind(disk) + "  " + utils::formatBytes(disk.sizeBytes), card.w - 32.0F, 11.0F), card.x + 16.0F, y + 31.0F, t.textDim, 11.0F);
                        if (const auto entry = shared(disk.name)->entry.get(); entry != nullptr)
                        {
                            const auto [text, color] = verdict(entry->report, t);
                            ui::drawPill(ctx.r, card.x + 14.0F, y + 49.0F, 16.0F, text, color, ui::withAlpha(color, 26), 11.0F, true);
                        }
                        ctx.addHit(card, [this, name = disk.name](const ui::MouseClick&) { m_selected = name; });
                        y += kCard + 10.0F;
                    }
                    ctx.endScroll();
                }

                void renderReport(ui::UiContext& ctx, const ui::Rect& rect, const storage::Disk& disk)
                {
                    const auto& t = ctx.theme;
                    ui::drawPanel(ctx.r, rect, t);
                    const auto data = shared(disk.name);
                    const bool busy = data->busy.load();
                    const auto entry = data->entry.get();
                    if (entry == nullptr || busy)
                    {
                        intro(ctx, rect, disk, busy);
                        return;
                    }
                    const auto& report = entry->report;
                    const float x = rect.x + 18.0F;
                    ui::button(ctx, ui::Rect{rect.right() - 14.0F - 96.0F, rect.y + 12.0F, 96.0F, 30.0F}, "Read again", ui::ButtonKind::Secondary, [this, name = disk.name] { load(name); }, 12.0F);
                    ctx.r.drawText(ui::fitText(ctx.r, report.model.empty() ? disk.model : report.model, rect.w - 150.0F, 15.0F), x, rect.y + 14.0F, t.text, 15.0F);
                    ui::TextParts facts;
                    if (!report.firmware.empty())
                    {
                        facts.emplace_back("Firmware " + report.firmware, t.textDim);
                    }
                    if (!report.serial.empty())
                    {
                        facts.emplace_back("Serial " + report.serial, t.textDim);
                    }
                    facts.emplace_back("Read at " + entry->loadedAt, t.textFaint);
                    while (facts.size() > 1 && ui::metaLineWidth(ctx.r, facts, 11.0F) > rect.w - 150.0F)
                    {
                        facts.pop_back();
                    }
                    ui::drawMetaLine(ctx.r, x, rect.y + 48.0F, facts, t.textFaint, 11.0F);
                    if (report.status != storage::SmartStatus::Ok)
                    {
                        const char* title = report.status == storage::SmartStatus::Standby ? "The disk is asleep" : (report.status == storage::SmartStatus::Unsupported ? "No SMART data" : "SMART data were not read");
                        ui::drawMessage(ctx.r, rect, title, report.message, t);
                        return;
                    }

                    float y = rect.y + 66.0F;
                    tiles(ctx, ui::Rect{x, y, rect.w - 36.0F, 58.0F}, report);
                    y += 70.0F;
                    std::vector<std::string> warnings = report.warnings;
                    if (!entry->failure.empty())
                    {
                        warnings.push_back("Older data are shown. " + entry->failure);
                    }
                    for (const auto& warning : warnings)
                    {
                        const ui::Rect line{x, y, rect.w - 36.0F, 26.0F};
                        ctx.r.fillRoundRect(line, 6.0F, ui::withAlpha(t.warn, 22));
                        ctx.r.drawText(ui::fitText(ctx.r, warning, line.w - 20.0F, 12.0F), line.x + 10.0F, line.y + 5.0F, t.warn, 12.0F);
                        y += 30.0F;
                    }
                    attributes(ctx, ui::Rect{rect.x + 8.0F, y, rect.w - 16.0F, rect.bottom() - y - 8.0F}, report);
                }

                void intro(ui::UiContext& ctx, const ui::Rect& rect, const storage::Disk& disk, bool busy)
                {
                    const auto& t = ctx.theme;
                    const float middle = rect.y + rect.h * 0.4F;
                    const ui::Rect message{rect.x + 12.0F, middle - 60.0F, rect.w - 24.0F, 60.0F};
                    if (busy)
                    {
                        ui::drawMessage(ctx.r, message, "Reading SMART data\xE2\x80\xA6", "Confirm the password dialog if one is shown", t);
                        return;
                    }
                    if (m_smartctl < 0)
                    {
                        m_smartctl = findProgram("smartctl").empty() ? 0 : 1;
                    }
                    if (m_smartctl == 0)
                    {
                        ui::drawMessage(ctx.r, message, "smartctl is not installed", "Install the package smartmontools to see the health of your disks", t);
                        ui::button(ctx, ui::Rect{rect.x + (rect.w - 120.0F) / 2.0F, middle + 12.0F, 120.0F, 32.0F}, "Check again", ui::ButtonKind::Secondary, [this] { m_smartctl = -1; });
                        return;
                    }
                    ui::drawMessage(ctx.r, message, "The health of a disk can only be read by an administrator", "You will be asked for a password. The disk is not changed.", t);
                    ui::button(ctx, ui::Rect{rect.x + (rect.w - 150.0F) / 2.0F, middle + 12.0F, 150.0F, 34.0F}, "Read SMART data", ui::ButtonKind::Primary, [this, name = disk.name] { load(name); });
                }

                void tiles(ui::UiContext& ctx, const ui::Rect& rect, const storage::SmartReport& report) const
                {
                    const auto& t = ctx.theme;
                    const auto [status, statusColor] = verdict(report, t);
                    const auto count = [](const std::optional<std::uint64_t>& value) { return value.has_value() ? std::to_string(*value) : std::string("N/A"); };
                    const auto bytes = [](const std::optional<std::uint64_t>& value) { return value.has_value() ? utils::formatBytes(*value) : std::string("N/A"); };
                    const std::vector<ui::KeyValue> items = {
                        {"Health", status, statusColor},
                        {"Temperature", report.temperatureC.has_value() ? ui::formatValue(*report.temperatureC, ui::Unit::Celsius) : "N/A", t.text},
                        {"Life used", report.wearPercent.has_value() ? utils::formatPercent(*report.wearPercent, 0) : "N/A", report.wearPercent.value_or(0.0) >= 80.0 ? t.warn : t.text},
                        {"Powered on", report.powerOnHours.has_value() ? utils::formatCount(static_cast<double>(*report.powerOnHours)) + " h" : "N/A", t.text},
                        {"Written", bytes(report.bytesWritten), t.text},
                        {"Errors", count(report.errors), report.errors.value_or(0) > 0 ? t.warn : t.text},
                    };
                    const float w = (rect.w - 8.0F * static_cast<float>(items.size() - 1)) / static_cast<float>(items.size());
                    float x = rect.x;
                    for (const auto& item : items)
                    {
                        const ui::Rect tile{x, rect.y, w, rect.h};
                        ctx.r.fillRoundRect(tile, t.radiusSmall, t.inset);
                        ctx.r.drawText(ui::fitText(ctx.r, item.key, w - 16.0F, 11.0F), tile.x + 10.0F, tile.y + 9.0F, t.textFaint, 11.0F);
                        const float size = ctx.r.textWidth(item.value, 15.0F) > w - 16.0F ? 12.0F : 15.0F;
                        ctx.r.drawText(ui::fitText(ctx.r, item.value, w - 16.0F, size), tile.x + 10.0F, tile.y + 29.0F, item.color, size);
                        x += w + 8.0F;
                    }
                }

                void attributes(ui::UiContext& ctx, const ui::Rect& rect, const storage::SmartReport& report)
                {
                    const auto& t = ctx.theme;
                    const bool normalized = std::any_of(report.attributes.begin(), report.attributes.end(), [](const auto& item) { return item.normalized.has_value(); });
                    std::vector<ui::TableColumn> columns = {{"Attribute", 180.0F, 1.0F, false, false}, {"Value", 130.0F, 0.6F, true, false}};
                    if (normalized)
                    {
                        columns.push_back({"Health", 64.0F, 0.0F, true, false, false, 420.0F});
                        columns.push_back({"Worst", 60.0F, 0.0F, true, false, false, 480.0F});
                        columns.push_back({"Limit", 60.0F, 0.0F, true, false, false, 420.0F});
                    }
                    columns.push_back({"State", 80.0F, 0.0F, true, false});
                    const int last = static_cast<int>(columns.size()) - 1;
                    ui::TableModel model;
                    model.rows = report.attributes.size();
                    model.emptyText = "The disk lists no attributes";
                    model.cell = [&report, &t, last](std::size_t row, int column) -> ui::TableCell
                    {
                        const auto& item = report.attributes[row];
                        const auto number = [&t](const std::optional<int>& value) { return ui::TableCell{value.has_value() ? std::to_string(*value) : "-", t.textDim}; };
                        if (column == last)
                        {
                            switch (item.state)
                            {
                                case storage::AttributeState::Good: return {"OK", t.good};
                                case storage::AttributeState::Warning: return {"Attention", t.warn};
                                case storage::AttributeState::Failed: return {"Failed", t.crit};
                            }
                        }
                        switch (column)
                        {
                            case 0: return {item.id.empty() ? item.name : item.id + "  " + item.name, t.text};
                            case 1: return {item.value, t.text};
                            case 2: return number(item.normalized);
                            case 3: return number(item.worst);
                            default: return number(item.threshold);
                        }
                    };
                    ui::dataTable(ctx, rect, columns, model, m_table);
                }

                std::string m_selected;
                std::map<std::string, std::shared_ptr<Shared>> m_reports;
                ui::TableState m_table;
                ui::ScrollState m_listScroll;
                int m_smartctl = -1; // -1 = not checked yet
        };
    }

    std::unique_ptr<DiskTab> makeSmartTab(Services& services)
    {
        return std::make_unique<SmartTab>(services);
    }
}
