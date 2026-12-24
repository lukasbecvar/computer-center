#include "app/settings_panel.hpp"
#include "sensors/sensor_manager.hpp"
#include "ui/units.hpp"
#include "ui/widgets.hpp"
#include <algorithm>
#include <cmath>

namespace computer_center
{
    using ui::ButtonKind;
    using ui::Rect;

    void SettingsPanel::render(ui::UiContext& ctx, const Rect& window, const Host& host)
    {
        const auto& t = ctx.theme;
        AppConfig& config = host.config;
        ctx.r.fillRect(window, ui::Color{6, 8, 11, 170});
        ctx.addBlocker(window);
        ctx.addHit(window, [close = host.onClose](const ui::MouseClick&) { close(); }, false);

        const float w = std::min(600.0F, window.w - 40.0F);
        const float h = std::min(700.0F, window.h - 60.0F);
        const Rect panel{window.x + (window.w - w) / 2.0F, window.y + (window.h - h) / 2.0F, w, h};
        ui::drawPanel(ctx.r, panel, t);
        ctx.addHit(panel, [](const ui::MouseClick&) {}, false);
        ctx.r.drawText("Settings", panel.x + 24.0F, panel.y + 18.0F, t.text, 20.0F);
        ui::button(ctx, Rect{panel.right() - 24.0F - 74.0F, panel.y + 16.0F, 74.0F, 30.0F}, "Done", ButtonKind::Primary, host.onClose);

        const Rect body{panel.x + 24.0F, panel.y + 60.0F, panel.w - 36.0F, panel.h - 76.0F};
        constexpr float kRow = 44.0F;
        constexpr float kSection = 40.0F;
        const auto pageRows = static_cast<float>((host.pages.size() + 1) / 2);
        const float content = 4.0F * kSection + 9.0F * kRow + pageRows * 34.0F + 30.0F;
        const float width = ctx.beginScroll(body, content, m_scroll) - (m_scroll.max > 0.5F ? 6.0F : 12.0F);
        float y = body.y - m_scroll.offset;
        const float right = body.x + width;

        const auto section = [&](const char* title)
        {
            ctx.r.drawText(title, body.x, y + 16.0F, t.textFaint, 11.0F);
            y += kSection;
        };
        const auto label = [&](const char* title, const char* hint, float controlW)
        {
            ctx.r.fillRect(Rect{body.x, y, width, 1.0F}, t.borderSoft);
            const bool hasHint = *hint != '\0';
            ctx.r.drawText(ui::fitText(ctx.r, title, width - controlW - 12.0F, 13.0F), body.x, y + (hasHint ? 6.0F : 14.0F), t.text, 13.0F);
            ctx.r.drawText(ui::fitText(ctx.r, hint, width - controlW - 12.0F, 11.0F), body.x, y + 25.0F, t.textFaint, 11.0F);
        };
        const auto change = [&host](auto action)
        {
            return [action, notify = host.onChange]
            {
                action();
                notify();
            };
        };
        const auto switchRow = [&](const char* title, const char* hint, bool& value)
        {
            label(title, hint, 44.0F);
            const Rect row{body.x, y, width, kRow};
            ui::toggle(ctx, Rect{right - 36.0F, y + 12.0F, 36.0F, 20.0F}, value, ctx.hovered(row));
            ctx.addHit(row, [&value, notify = host.onChange](const ui::MouseClick&)
            {
                value = !value;
                notify();
            });
            y += kRow;
        };
        const auto choiceRow = [&](const char* title, const char* hint, int& value, const std::vector<std::pair<const char*, int>>& options, float controlW)
        {
            label(title, hint, controlW);
            std::vector<std::string> labels;
            int active = -1;
            for (std::size_t i = 0; i < options.size(); ++i)
            {
                labels.emplace_back(options[i].first);
                active = options[i].second == value ? static_cast<int>(i) : active;
            }
            ui::segmented(ctx, Rect{right - controlW, y + 7.0F, controlW, 30.0F}, labels, active, [&value, options, notify = host.onChange](int index)
            {
                value = options[static_cast<std::size_t>(index)].second;
                notify();
            });
            y += kRow;
        };

        section("MONITORING");
        choiceRow("System", "CPU, memory, network, disks", config.refreshIntervalMs, {{"0.5 s", 500}, {"1 s", 1000}, {"2 s", 2000}, {"5 s", 5000}, {"10 s", 10000}}, 270.0F);
        choiceRow("Temperatures", "", config.sensorIntervalMs, {{"0.5 s", 500}, {"1 s", 1000}, {"2 s", 2000}, {"5 s", 5000}, {"10 s", 10000}}, 270.0F);

        section("TEMPERATURE ALARMS");
        label("Warning at", "Drives use the limits of their maker", 130.0F);
        ui::button(ctx, Rect{right - 30.0F, y + 8.0F, 30.0F, 28.0F}, "+", ButtonKind::Secondary, change([&config] { config.warningTempC = std::min(kWarningTempMaxC, std::round(config.warningTempC) + 1.0); }));
        ui::drawTextCentered(ctx.r, Rect{right - 100.0F, y + 8.0F, 70.0F, 28.0F}, ui::formatValue(config.warningTempC, ui::Unit::Celsius), t.text, 13.0F);
        ui::button(ctx, Rect{right - 130.0F, y + 8.0F, 30.0F, 28.0F}, "\xE2\x88\x92", ButtonKind::Secondary, change([&config] { config.warningTempC = std::max(kWarningTempMinC, std::round(config.warningTempC) - 1.0); }));
        y += kRow;
        switchRow("Notifications", host.dbusAvailable ? "Tell me when a sensor gets too hot" : "Not available: no session bus", config.enableNotifications);
        choiceRow("Repeat after", "", config.alarmCooldownSeconds, {{"30 s", 30}, {"1 min", 60}, {"5 min", 300}, {"15 min", 900}}, 250.0F);

        section("WINDOW");
        switchRow("Tray icon", host.trayAvailable || !config.showTray ? "" : "This desktop does not show tray icons", config.showTray);
        switchRow("Close to tray", "Keep watching temperatures in the background", config.closeToTray);
        switchRow("Start with the system", "", config.startWithSystem);
        switchRow("Start hidden", "Only when a tray is available", config.startMinimized);

        section("PAGES");
        const float half = width / 2.0F;
        for (std::size_t i = 0; i < host.pages.size(); ++i)
        {
            const auto& [id, title] = host.pages[i];
            const Rect row{body.x + (i % 2 == 0 ? 0.0F : half), y + static_cast<float>(i / 2) * 34.0F, half - 8.0F, 32.0F};
            const bool visible = !config.hiddenPages.contains(id);
            const Rect box{row.x, row.y + 7.0F, 18.0F, 18.0F};
            ui::checkbox(ctx, box, visible, {});
            ctx.r.drawText(title, row.x + 28.0F, row.y + 8.0F, visible ? t.text : t.textDim, 13.0F);
            ctx.addHit(row, [&config, page = id, notify = host.onChange](const ui::MouseClick&)
            {
                if (config.hiddenPages.erase(page) == 0)
                {
                    config.hiddenPages.insert(page);
                }
                notify();
            });
        }
        ctx.endScroll();
    }
}
