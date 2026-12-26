#include "pages/page.hpp"
#include "pages/services.hpp"
#include "ui/chart.hpp"
#include "ui/text_field.hpp"
#include <algorithm>
#include <array>
#include <cstdio>
#include <optional>

namespace computer_center::pages
{
    namespace
    {
        constexpr float kGap = 14.0F;

        struct Category
        {
            const char* name;
            std::optional<SensorCategory> category; // empty = all
        };
        constexpr std::array<Category, 7> kCategories = {{
            {"All", std::nullopt},
            {"CPU", SensorCategory::CPU},
            {"GPU", SensorCategory::GPU},
            {"Storage", SensorCategory::Storage},
            {"Board", SensorCategory::Motherboard},
            {"Other", SensorCategory::Other},
            {"Fans", SensorCategory::Fan},
        }};

        const char* tag(SensorCategory category)
        {
            switch (category)
            {
                case SensorCategory::CPU: return "CPU";
                case SensorCategory::GPU: return "GPU";
                case SensorCategory::Storage: return "SSD";
                case SensorCategory::Motherboard: return "MB";
                case SensorCategory::Other: return "SYS";
                case SensorCategory::Fan: return "FAN";
            }
            return "SYS";
        }

        std::string degrees(double value)
        {
            return ui::formatValue(value, ui::Unit::Celsius);
        }

        std::string reading(const Sensor& sensor, double value)
        {
            return ui::formatValue(value, sensor.isFan() ? ui::Unit::Rpm : ui::Unit::Celsius);
        }

        ui::Color colorOf(SensorStatus status, const ui::Theme& t)
        {
            switch (status)
            {
                case SensorStatus::Normal: return t.good;
                case SensorStatus::Warning: return t.warn;
                case SensorStatus::Critical: return t.crit;
                case SensorStatus::Unavailable: return t.muted;
            }
            return t.muted;
        }

        // the sensor-watch application as one page
        class TemperaturesPage final : public Page
        {
            public:
                explicit TemperaturesPage(Services& services): Page(services) { m_name.setMaxLength(64); }
                const char* id() const override { return "temperatures"; }
                const char* title() const override { return "Temperatures"; }
                bool hasCharts() const override { return true; }
                void onHide() override { stopRenaming(); }
                void onRefresh() override
                {
                    m_services.monitor.requestRediscovery();
                    m_services.message("Looking for sensors");
                }

                std::vector<HeaderAction> actions() override
                {
                    return {
                        {"Refresh", [this] { onRefresh(); }},
                        {"Reset min/max", [this]
                        {
                            m_services.sensors.resetMinMaxAll();
                            m_services.message("Minimum and maximum reset");
                        }},
                    };
                }

                ui::TextParts summary(const ui::Theme& t) const override
                {
                    int count = 0;
                    int warnings = 0;
                    int critical = 0;
                    for (const auto& sensor : m_services.sensors.all())
                    {
                        if (sensor->visible())
                        {
                            ++count;
                            warnings += sensor->status() == SensorStatus::Warning ? 1 : 0;
                            critical += sensor->status() == SensorStatus::Critical ? 1 : 0;
                        }
                    }
                    ui::TextParts parts = {{std::to_string(count) + (count == 1 ? " sensor" : " sensors"), t.textDim}};
                    if (critical > 0)
                    {
                        parts.emplace_back(std::to_string(critical) + " critical", t.crit);
                    }
                    if (warnings > 0)
                    {
                        parts.emplace_back(std::to_string(warnings) + (warnings == 1 ? " warning" : " warnings"), t.warn);
                    }
                    if (critical + warnings == 0 && count > 0)
                    {
                        parts.emplace_back("all normal", t.good);
                    }
                    return parts;
                }

                bool onEvent(const SDL_Event& event) override
                {
                    if (m_renaming.empty())
                    {
                        if (event.type != SDL_EVENT_KEY_DOWN)
                        {
                            return false;
                        }
                        if (event.key.key == SDLK_UP || event.key.key == SDLK_DOWN)
                        {
                            moveSelection(event.key.key == SDLK_UP ? -1 : 1);
                            return true;
                        }
                        return false;
                    }
                    const auto result = m_name.onEvent(event);
                    if (result == ui::TextField::Result::Submitted)
                    {
                        commitName();
                    }
                    else if (result == ui::TextField::Result::Cancelled)
                    {
                        stopRenaming();
                    }
                    return result != ui::TextField::Result::Ignored;
                }

                void render(ui::UiContext& ctx, const ui::Rect& rect) override
                {
                    const auto list = listed();
                    if (m_selected.empty() || m_services.sensors.findById(m_selected) == nullptr)
                    {
                        m_selected = list.empty() ? "" : list.front()->id();
                    }
                    ui::Rect listArea;
                    ui::Rect chartArea;
                    ui::Rect infoArea;
                    if (rect.w >= 640.0F)
                    {
                        const float rightW = std::clamp(rect.w * 0.46F, 320.0F, 620.0F);
                        listArea = ui::Rect{rect.x, rect.y, rect.w - rightW - 18.0F, rect.h};
                        const float infoH = std::min(356.0F, rect.h * 0.56F);
                        chartArea = ui::Rect{rect.right() - rightW, rect.y, rightW, rect.h - infoH - kGap};
                        infoArea = ui::Rect{chartArea.x, chartArea.bottom() + kGap, rightW, infoH};
                    }
                    else
                    {
                        const float third = rect.h / 3.0F;
                        listArea = ui::Rect{rect.x, rect.y, rect.w, third};
                        chartArea = ui::Rect{rect.x, rect.y + third + kGap, rect.w, third - kGap};
                        infoArea = ui::Rect{rect.x, rect.y + third * 2.0F + kGap, rect.w, third - kGap};
                    }
                    renderList(ctx, listArea, list);
                    const auto sensor = m_services.sensors.findById(m_selected);
                    renderChart(ctx, chartArea, sensor);
                    renderInfo(ctx, infoArea, sensor);
                }

            private:
                using SensorPtr = std::shared_ptr<Sensor>;

                std::vector<SensorPtr> listed() const
                {
                    std::vector<SensorPtr> result;
                    const auto wanted = kCategories[static_cast<std::size_t>(m_category)].category;
                    for (const auto& sensor : m_services.sensors.all())
                    {
                        if ((m_showHidden || sensor->visible()) && (!wanted.has_value() || sensor->category() == *wanted))
                        {
                            result.push_back(sensor);
                        }
                    }
                    return result;
                }

                void moveSelection(int step)
                {
                    const auto list = listed();
                    if (list.empty())
                    {
                        return;
                    }
                    const auto it = std::find_if(list.begin(), list.end(), [this](const SensorPtr& sensor) { return sensor->id() == m_selected; });
                    const int current = it != list.end() ? static_cast<int>(it - list.begin()) : 0;
                    const int next = std::clamp(current + step, 0, static_cast<int>(list.size()) - 1);
                    m_selected = list[static_cast<std::size_t>(next)]->id();
                    m_reveal = next;
                }

                void startRenaming(const SensorPtr& sensor)
                {
                    if (sensor == nullptr)
                    {
                        return;
                    }
                    m_selected = sensor->id();
                    m_renaming = sensor->id();
                    m_name.setText(sensor->displayName());
                    m_name.focus();
                }

                void stopRenaming()
                {
                    m_renaming.clear();
                    m_name.blur();
                }

                void commitName()
                {
                    if (const auto sensor = m_services.sensors.findById(m_renaming))
                    {
                        // an empty name or the default one removes the custom name
                        const std::string text = m_name.text();
                        const bool blank = text.find_first_not_of(" \t") == std::string::npos;
                        sensor->setDisplayName(blank || text == sensor->name() ? "" : text);
                        m_services.saveConfig();
                        m_services.message(blank ? "Default name restored" : "Sensor renamed");
                    }
                    stopRenaming();
                }

                void renderList(ui::UiContext& ctx, const ui::Rect& area, const std::vector<SensorPtr>& list)
                {
                    ui::Renderer& r = ctx.r;
                    const auto& t = ctx.theme;
                    std::vector<std::string> labels;
                    for (const auto& category : kCategories)
                    {
                        labels.emplace_back(category.name);
                    }
                    const std::size_t hidden = [this]
                    {
                        const auto all = m_services.sensors.all();
                        return static_cast<std::size_t>(std::count_if(all.begin(), all.end(), [](const SensorPtr& sensor) { return !sensor->visible(); }));
                    }();
                    const float hiddenW = hidden > 0 || m_showHidden ? 84.0F : 0.0F;
                    ui::segmented(ctx, ui::Rect{area.x, area.y, area.w - (hiddenW > 0.0F ? hiddenW + 8.0F : 0.0F), 32.0F}, labels, m_category, [this](int index)
                    {
                        stopRenaming();
                        m_category = index;
                        m_scroll = {};
                    });
                    if (hiddenW > 0.0F)
                    {
                        const ui::Rect box{area.right() - hiddenW, area.y, hiddenW, 32.0F};
                        ui::button(ctx, box, m_showHidden ? "Hide " + std::to_string(hidden) : "Hidden " + std::to_string(hidden), ui::ButtonKind::Ghost, [this] { m_showHidden = !m_showHidden; }, 12.0F);
                        if (ctx.hovered(box))
                        {
                            ctx.setTooltip(m_showHidden ? "Leave hidden sensors out of the list" : "Show hidden sensors in the list");
                        }
                    }

                    const ui::Rect viewport{area.x, area.y + 44.0F, area.w, area.h - 44.0F};
                    if (list.empty())
                    {
                        ui::drawMessage(r, viewport, m_services.sensors.all().empty() ? "No sensors found" : "No sensors in this category", {}, t);
                        return;
                    }
                    constexpr float kCard = 72.0F;
                    constexpr float kStep = kCard + 10.0F;
                    if (m_reveal >= 0)
                    {
                        const float top = static_cast<float>(m_reveal) * kStep;
                        m_scroll.offset = std::clamp(m_scroll.offset, top + kCard - viewport.h, top);
                        m_reveal = -1;
                    }
                    const float width = ctx.beginScroll(viewport, static_cast<float>(list.size()) * kStep - 10.0F, m_scroll);
                    float y = viewport.y - m_scroll.offset;
                    for (const auto& sensor : list)
                    {
                        const ui::Rect card{viewport.x, y, width, kCard};
                        y += kStep;
                        if (!card.intersect(viewport).empty())
                        {
                            renderCard(ctx, card, sensor);
                        }
                    }
                    ctx.endScroll();
                }

                void renderCard(ui::UiContext& ctx, const ui::Rect& card, const SensorPtr& sensor)
                {
                    ui::Renderer& r = ctx.r;
                    const auto& t = ctx.theme;
                    const bool selected = sensor->id() == m_selected;
                    const auto status = sensor->status();
                    const ui::Color color = colorOf(status, t);
                    const bool dimmed = !sensor->visible();
                    r.fillRoundRect(card, t.radius, selected ? t.panelAlt : (ctx.hovered(card) ? ui::mix(t.panel, t.panelAlt, 0.5F) : t.panel));
                    r.strokeRoundRect(card, t.radius, selected ? ui::withAlpha(t.accent, 150) : t.borderSoft, selected ? 1.3F : 1.0F);
                    ctx.addHit(card, [this, sensor](const ui::MouseClick&)
                    {
                        if (m_renaming != sensor->id())
                        {
                            stopRenaming();
                        }
                        m_selected = sensor->id();
                    });

                    const ui::Rect tile{card.x + 14.0F, card.y + 16.0F, 40.0F, 40.0F};
                    r.fillRoundRect(tile, 9.0F, ui::withAlpha(color, 30));
                    ui::drawTextCentered(r, tile, tag(sensor->category()), color, 11.0F);
                    const ui::Rect box{card.right() - 32.0F, card.y + 27.0F, 18.0F, 18.0F};
                    ui::checkbox(ctx, box, sensor->visible(), [this, sensor]
                    {
                        sensor->setVisible(!sensor->visible());
                        m_services.saveConfig();
                    });
                    if (ctx.hovered(box))
                    {
                        ctx.setTooltip(sensor->visible() ? "Hide this sensor" : "Show this sensor");
                    }

                    const float right = box.x - 16.0F;
                    const std::string value = sensor->available() ? reading(*sensor, sensor->current()) : "--";
                    const float valueW = r.textWidth(value, 22.0F);
                    r.drawText(value, right - valueW, card.y + 12.0F, dimmed ? t.textDim : t.text, 22.0F);
                    const std::string state = Sensor::statusName(status);
                    const float pillW = ui::pillWidth(r, state, 18.0F, 11.0F, true);
                    ui::drawPill(r, right - pillW, card.y + 42.0F, 18.0F, state, color, ui::withAlpha(color, 26), 11.0F, true);

                    const float x = tile.right() + 14.0F;
                    const float w = right - std::max(valueW, pillW) - x - 14.0F;
                    r.drawText(ui::fitText(r, sensor->displayName(), w, 15.0F), x, card.y + 12.0F, dimmed ? t.textDim : t.text, 15.0F);
                    r.drawText(ui::fitText(r, sensor->source(), w, 11.0F), x, card.y + 33.0F, t.textDim, 11.0F);
                    if (sensor->hasValue())
                    {
                        std::string range = "min " + reading(*sensor, sensor->minValue()) + "   max " + reading(*sensor, sensor->maxValue());
                        if (r.textWidth(range, 11.0F) > w)
                        {
                            range = "max " + reading(*sensor, sensor->maxValue()); // the more useful one when space is short
                        }
                        r.drawText(ui::fitText(r, range, w, 11.0F), x, card.y + 50.0F, t.textFaint, 11.0F);
                    }
                }

                void renderChart(ui::UiContext& ctx, const ui::Rect& rect, const SensorPtr& sensor) const
                {
                    ui::Renderer& r = ctx.r;
                    const auto& t = ctx.theme;
                    ui::drawPanel(r, rect, t);
                    if (sensor == nullptr)
                    {
                        ui::drawMessage(r, rect, "Select a sensor to see its history", {}, t);
                        return;
                    }
                    const auto status = sensor->status();
                    r.drawText(ui::fitText(r, sensor->displayName(), rect.w * 0.55F, 13.0F), rect.x + 18.0F, rect.y + 14.0F, t.textDim, 13.0F);
                    const std::string value = sensor->available() ? reading(*sensor, sensor->current()) : "Unavailable";
                    r.drawText(value, rect.x + 18.0F, rect.y + 34.0F, t.text, 22.0F);
                    const float pillX = rect.x + 28.0F + r.textWidth(value, 22.0F);
                    const float pillEnd = pillX + ui::drawPill(r, pillX, rect.y + 38.0F, 20.0F, Sensor::statusName(status), colorOf(status, t), ui::withAlpha(colorOf(status, t), 26), 11.0F, true);

                    const auto samples = m_services.history(SensorMonitor::historyKey(sensor->id()));
                    if (!samples.empty())
                    {
                        double low = samples.front().value;
                        double high = low;
                        double sum = 0.0;
                        for (const auto& sample : samples)
                        {
                            low = std::min(low, sample.value);
                            high = std::max(high, sample.value);
                            sum += sample.value;
                        }
                        char text[96];
                        const double average = sum / static_cast<double>(samples.size());
                        if (sensor->isFan())
                        {
                            std::snprintf(text, sizeof(text), "min %.0f   avg %.0f   max %.0f", low, average, high);
                        }
                        else
                        {
                            std::snprintf(text, sizeof(text), "min %.1f\xC2\xB0   avg %.1f\xC2\xB0   max %.1f\xC2\xB0", low, average, high);
                        }
                        if (rect.right() - 18.0F - r.textWidth(text, 11.0F) > pillEnd + 10.0F)
                        {
                            ui::drawTextRight(r, rect.right() - 18.0F, rect.y + 43.0F, text, t.textFaint, 11.0F);
                        }
                    }
                    ui::ChartOptions options;
                    options.unit = sensor->isFan() ? ui::Unit::Rpm : ui::Unit::Celsius;
                    options.windowSec = m_services.windowSeconds();
                    options.minSpan = sensor->isFan() ? 1000.0 : 6.0;
                    options.warn = sensor->warningThreshold().value_or(0.0);
                    options.crit = sensor->criticalThreshold().value_or(0.0);
                    ui::drawTimeSeriesChart(ctx, ui::Rect{rect.x + 10.0F, rect.y + 72.0F, rect.w - 24.0F, rect.h - 82.0F}, {{sensor->isFan() ? "Speed" : "Temperature", t.accent, samples}}, options);
                }

                void renderInfo(ui::UiContext& ctx, const ui::Rect& rect, const SensorPtr& sensor)
                {
                    ui::Renderer& r = ctx.r;
                    const auto& t = ctx.theme;
                    if (rect.h < 60.0F)
                    {
                        return;
                    }
                    ui::drawPanel(r, rect, t);
                    r.drawText("Details", rect.x + 18.0F, rect.y + 16.0F, t.text, 13.0F);
                    if (sensor == nullptr)
                    {
                        return;
                    }
                    float y = rect.y + 46.0F;
                    if (m_renaming == sensor->id())
                    {
                        m_name.render(ctx, ui::Rect{rect.x + 18.0F, y, rect.w - 36.0F, 32.0F}, sensor->name());
                        y += 40.0F;
                        ui::button(ctx, ui::Rect{rect.x + 18.0F, y, 80.0F, 30.0F}, "Save", ui::ButtonKind::Primary, [this] { commitName(); });
                        ui::button(ctx, ui::Rect{rect.x + 106.0F, y, 80.0F, 30.0F}, "Cancel", ui::ButtonKind::Secondary, [this] { stopRenaming(); });
                        ui::button(ctx, ui::Rect{rect.x + 194.0F, y, 84.0F, 30.0F}, "Default", ui::ButtonKind::Ghost, [this]
                        {
                            m_name.setText({});
                            commitName();
                        });
                        y += 40.0F;
                    }
                    else
                    {
                        ui::button(ctx, ui::Rect{rect.right() - 96.0F, rect.y + 10.0F, 78.0F, 28.0F}, "Rename", ui::ButtonKind::Secondary, [this, sensor] { startRenaming(sensor); }, 12.0F);
                    }

                    const ui::Rect body{rect.x + 18.0F, y, rect.w - 28.0F, rect.bottom() - y - 8.0F};
                    std::vector<ui::KeyValue> rows = {
                        {"Current", sensor->available() ? reading(*sensor, sensor->current()) : "Unavailable", colorOf(sensor->status(), t)},
                        {"Minimum / maximum", sensor->hasValue() ? reading(*sensor, sensor->minValue()) + " / " + reading(*sensor, sensor->maxValue()) : "--", t.text},
                        {"Critical at", sensor->criticalThreshold().has_value() ? degrees(*sensor->criticalThreshold()) : "N/A", t.text},
                        {"Category", Sensor::categoryName(sensor->category()), t.textDim},
                        {"Default name", sensor->name(), t.textDim},
                        {"Source", sensor->source(), t.textDim},
                        {"Sensor ID", sensor->id(), t.textDim},
                    };
                    if (sensor->isFan())
                    {
                        // no limits and no alarm for a speed
                        std::erase_if(rows, [](const ui::KeyValue& item) { return item.key == "Critical at"; });
                        const float fanWidth = ctx.beginScroll(body, static_cast<float>(rows.size()) * ui::kKeyValueRowHeight, m_infoScroll) - (m_infoScroll.max > 0.5F ? 0.0F : 10.0F);
                        ui::drawKeyValueRows(ctx, ui::Rect{body.x, body.y - m_infoScroll.offset, fanWidth, 0.0F}, rows);
                        ctx.endScroll();
                        return;
                    }
                    constexpr float kControl = 34.0F;
                    const float content = 2.0F * kControl + static_cast<float>(rows.size()) * ui::kKeyValueRowHeight;
                    const float width = ctx.beginScroll(body, content, m_infoScroll) - (m_infoScroll.max > 0.5F ? 0.0F : 10.0F);
                    float line = body.y - m_infoScroll.offset;
                    // alarm switch
                    const ui::Rect alarm{body.x, line, width, kControl};
                    r.drawText("Notify when too hot", alarm.x, alarm.y + 8.0F, t.textDim, 12.0F);
                    ui::toggle(ctx, ui::Rect{alarm.right() - 36.0F, alarm.y + 7.0F, 36.0F, 20.0F}, sensor->alarmEnabled(), ctx.hovered(alarm));
                    ctx.addHit(alarm, [this, sensor](const ui::MouseClick&)
                    {
                        sensor->setAlarmEnabled(!sensor->alarmEnabled());
                        m_services.saveConfig();
                    });
                    line += kControl;
                    // own limit of this sensor
                    r.fillRect(ui::Rect{body.x, line, width, 1.0F}, t.borderSoft);
                    const bool custom = sensor->config().warningThreshold.has_value();
                    r.drawText(custom ? "Own limit" : "Warning at", body.x, line + 8.0F, t.textDim, 12.0F);
                    const float right = body.x + width;
                    const double warning = sensor->warningThreshold().value_or(m_services.config.warningTempC);
                    ui::button(ctx, ui::Rect{right - 26.0F, line + 5.0F, 26.0F, 24.0F}, "+", ui::ButtonKind::Secondary, [this, sensor, warning] { setLimit(sensor, warning + 1.0); });
                    ui::drawTextCentered(r, ui::Rect{right - 96.0F, line + 5.0F, 70.0F, 24.0F}, degrees(warning), t.text, 12.0F);
                    ui::button(ctx, ui::Rect{right - 122.0F, line + 5.0F, 26.0F, 24.0F}, "\xE2\x88\x92", ui::ButtonKind::Secondary, [this, sensor, warning] { setLimit(sensor, warning - 1.0); });
                    if (custom)
                    {
                        ui::button(ctx, ui::Rect{right - 186.0F, line + 5.0F, 58.0F, 24.0F}, "Default", ui::ButtonKind::Ghost, [this, sensor]
                        {
                            auto config = sensor->config();
                            config.warningThreshold.reset();
                            config.criticalThreshold.reset();
                            sensor->applyConfig(config);
                            m_services.saveConfig();
                        }, 12.0F);
                    }
                    line += kControl;
                    r.fillRect(ui::Rect{body.x, line, width, 1.0F}, t.borderSoft);
                    ui::drawKeyValueRows(ctx, ui::Rect{body.x, line, width, 0.0F}, rows);
                    ctx.endScroll();
                }

                void setLimit(const SensorPtr& sensor, double warning) const
                {
                    auto config = sensor->config();
                    config.warningThreshold = std::clamp(warning, 20.0, kWarningTempMaxC);
                    // critical has to stay above the warning
                    if (sensor->criticalThreshold().value_or(1000.0) <= *config.warningThreshold)
                    {
                        config.criticalThreshold = *config.warningThreshold + 5.0;
                    }
                    sensor->applyConfig(config);
                    m_services.saveConfig();
                }

                int m_category = 0;
                std::string m_selected;
                std::string m_renaming; // id of the sensor being renamed
                ui::TextField m_name;
                bool m_showHidden = false;
                int m_reveal = -1;
                ui::ScrollState m_scroll;
                ui::ScrollState m_infoScroll;
        };
    }

    std::unique_ptr<Page> makeTemperaturesPage(Services& services)
    {
        return std::make_unique<TemperaturesPage>(services);
    }
}
