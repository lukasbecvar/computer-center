#include "app/app.hpp"
#include "ui/units.hpp"
#include "ui/widgets.hpp"
#include "utils/logger.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>

namespace computer_center
{
    using ui::ButtonKind;
    using ui::Color;
    using ui::Rect;

    namespace
    {
        constexpr float kTitleHeight = 44.0F;
        constexpr float kWindowButton = 46.0F;
        constexpr float kHeaderHeight = 68.0F;
        constexpr float kStatusHeight = 28.0F;
        constexpr float kPadding = 24.0F;
        constexpr Color kWhite{255, 255, 255, 255};

        struct Range
        {
            const char* label;
            int minutes; // 0 = everything
        };
        constexpr std::array<Range, 7> kRanges = {{{"5m", 5}, {"15m", 15}, {"30m", 30}, {"1h", 60}, {"3h", 180}, {"12h", 720}, {"All", 0}}};

        std::string interval(int milliseconds)
        {
            char text[32];
            std::snprintf(text, sizeof(text), milliseconds % 1000 == 0 ? "%.0f s" : "%.1f s", milliseconds / 1000.0);
            return text;
        }

        void drawLogo(ui::Renderer& r, const Rect& rect, const ui::Theme& t)
        {
            r.fillRoundRectGradient(rect, 7.0F, ui::mix(t.accent, kWhite, 0.18F), ui::mix(t.accent, Color{40, 60, 160, 255}, 0.35F));
            const float x = rect.x;
            const float y = rect.y;
            r.drawPolyline({{x + 4.0F, y + 13.0F}, {x + 8.0F, y + 13.0F}, {x + 10.5F, y + 7.0F}, {x + 13.5F, y + 18.0F}, {x + 16.0F, y + 11.0F}, {x + 17.5F, y + 13.0F}, {x + 20.0F, y + 13.0F}}, {}, kWhite, 1.7F);
        }
    }

    float App::sidebarWidth() const
    {
        return m_width < 1200.0F ? 180.0F : 224.0F;
    }

    void App::render()
    {
        int w = 0;
        int h = 0;
        SDL_GetWindowSize(m_window, &w, &h);
        m_width = static_cast<float>(w);
        m_height = static_cast<float>(h);
        // window coordinates everywhere, also when the desktop scales the window
        int pixelsW = 0;
        int pixelsH = 0;
        SDL_GetRenderOutputSize(m_sdlRenderer, &pixelsW, &pixelsH);
        SDL_SetRenderScale(m_sdlRenderer, static_cast<float>(pixelsW) / std::max(1.0F, m_width), static_cast<float>(pixelsH) / std::max(1.0F, m_height));

        m_ctx->beginFrame();
        m_renderer->clear(m_theme.bg);
        m_ctx->setInputBlocked(m_settingsOpen);
        const float left = sidebarWidth() + kPadding;
        const Rect header{left, kTitleHeight, m_width - left - kPadding, kHeaderHeight};
        const Rect content{left, header.bottom(), header.w, m_height - header.bottom() - kStatusHeight - 12.0F};
        renderPage(content);
        renderHeader(header);
        renderSidebar();
        renderStatusBar(Rect{sidebarWidth(), m_height - kStatusHeight, m_width - sidebarWidth(), kStatusHeight});
        if (m_settingsOpen)
        {
            m_ctx->setInputBlocked(false);
            std::vector<std::pair<std::string, std::string>> names;
            for (const auto& page : m_pages)
            {
                if (page != m_pages.front()) // the dashboard always stays
                {
                    names.emplace_back(page->id(), page->title());
                }
            }
            const Rect area{0.0F, kTitleHeight, m_width, m_height - kTitleHeight};
            m_settings.render(*m_ctx, area, SettingsPanel::Host{m_config, std::move(names), [this] { configChanged(); }, [this] { m_settingsOpen = false; }, m_tray.isAvailable(), m_dbus.isConnected()});
        }
        renderTitleBar();
        if (!m_maximized)
        {
            m_renderer->drawRect(Rect{0.0F, 0.0F, m_width, m_height}, m_theme.border);
        }
        m_ctx->drawTooltip(Rect{0.0F, 0.0F, m_width, m_height});
        m_renderer->present();
    }

    void App::renderPage(const Rect& rect)
    {
        auto& page = *m_pages[m_current];
        try
        {
            page.render(*m_ctx, rect);
        }
        catch (const std::exception& error)
        {
            // the other pages keep working
            m_ctx->resetClips();
            ui::drawPanel(*m_renderer, rect, m_theme);
            ui::drawMessage(*m_renderer, rect, std::string("The page ") + page.title() + " has a problem", error.what(), m_theme);
            utils::logError(std::string("page ") + page.id() + ": " + error.what());
        }
    }

    void App::renderTitleBar()
    {
        ui::Renderer& r = *m_renderer;
        const ui::Theme& t = m_theme;
        r.fillRect(Rect{0.0F, 0.0F, m_width, kTitleHeight}, t.chrome);
        r.fillRect(Rect{0.0F, kTitleHeight - 1.0F, m_width, 1.0F}, t.borderSoft);
        drawLogo(r, Rect{14.0F, 10.0F, 24.0F, 24.0F}, t);
        const float baseline = std::round(kTitleHeight / 2.0F + 5.0F);
        r.drawText("Computer Center", 49.0F, baseline - r.textAscent(15.0F), t.text, 15.0F);

        const Rect close{m_width - kWindowButton, 0.0F, kWindowButton, kTitleHeight - 1.0F};
        const Rect maximize{close.x - kWindowButton, 0.0F, kWindowButton, close.h};
        const Rect minimize{maximize.x - kWindowButton, 0.0F, kWindowButton, close.h};
        const bool live = m_monitoring;
        const std::string status = live ? "Live  " + interval(m_config.refreshIntervalMs) : "Paused";
        const Color color = live ? t.good : t.warn;
        ui::drawPill(r, minimize.x - 14.0F - ui::pillWidth(r, status, 22.0F, 11.0F, true), 11.0F, 22.0F, status, color, ui::withAlpha(color, 26), 11.0F, true);

        constexpr Color kHover{34, 38, 48, 255};
        const float cy = std::round(kTitleHeight / 2.0F);
        const auto symbol = [&](const Rect& box, const Color& background, const Color& active)
        {
            const bool hover = m_ctx->hovered(box);
            if (hover)
            {
                r.fillRect(box, background);
            }
            return std::pair<float, Color>{std::round(box.x + box.w / 2.0F), hover ? active : t.textDim};
        };
        {
            const auto [cx, ink] = symbol(minimize, kHover, t.text);
            r.drawLineAA(cx - 5.5F, cy + 0.5F, cx + 5.5F, cy + 0.5F, ink, 1.3F);
        }
        {
            const auto [cx, ink] = symbol(maximize, kHover, t.text);
            if (m_maximized)
            {
                r.strokeRoundRect(Rect{cx - 2.5F, cy - 6.5F, 9.0F, 9.0F}, 2.0F, ink, 1.3F);
                r.fillRoundRect(Rect{cx - 6.5F, cy - 2.5F, 9.0F, 9.0F}, 2.0F, m_ctx->hovered(maximize) ? kHover : t.chrome);
                r.strokeRoundRect(Rect{cx - 6.5F, cy - 2.5F, 9.0F, 9.0F}, 2.0F, ink, 1.3F);
            }
            else
            {
                r.strokeRoundRect(Rect{cx - 5.5F, cy - 5.5F, 11.0F, 11.0F}, 2.5F, ink, 1.3F);
            }
        }
        {
            const auto [cx, ink] = symbol(close, Color{226, 62, 62, 255}, kWhite);
            r.drawLineAA(cx - 5.0F, cy - 5.0F, cx + 5.0F, cy + 5.0F, ink, 1.4F);
            r.drawLineAA(cx + 5.0F, cy - 5.0F, cx - 5.0F, cy + 5.0F, ink, 1.4F);
        }
        m_ctx->addHit(minimize, [this](const ui::MouseClick&) { SDL_MinimizeWindow(m_window); }, false);
        m_ctx->addHit(maximize, [this](const ui::MouseClick&) { toggleMaximized(); }, false);
        m_ctx->addHit(close, [this](const ui::MouseClick&) { requestClose(); }, false);
    }

    void App::renderSidebar()
    {
        ui::Renderer& r = *m_renderer;
        const ui::Theme& t = m_theme;
        const float barW = sidebarWidth();
        r.fillRect(Rect{0.0F, kTitleHeight, barW, m_height - kTitleHeight}, t.chrome);
        r.fillRect(Rect{barW - 1.0F, kTitleHeight, 1.0F, m_height - kTitleHeight}, t.borderSoft);
        float y = kTitleHeight + 18.0F;
        const float w = barW - 24.0F;
        bool computerSection = false;
        // all pages have to fit above the monitoring switch, also in the smallest window
        const auto pageCount = static_cast<float>(std::count_if(m_pages.begin(), m_pages.end(), [this](const auto& page) { return pageVisible(*page); }));
        const float step = std::min(40.0F, (m_height - 150.0F - y - 58.0F) / std::max(1.0F, pageCount));
        r.drawText("MONITORING", 26.0F, y, t.textFaint, 11.0F);
        y += 22.0F;
        for (std::size_t i = 0; i < m_pages.size(); ++i)
        {
            const auto& page = *m_pages[i];
            if (!pageVisible(page))
            {
                continue;
            }
            const std::string id = page.id();
            if (!computerSection && (id == "hardware" || id == "system" || id == "journal"))
            {
                computerSection = true;
                y += 14.0F;
                r.drawText("COMPUTER", 26.0F, y, t.textFaint, 11.0F);
                y += 22.0F;
            }
            const Rect item{12.0F, y, w, step - 4.0F};
            const bool active = i == m_current;
            const bool hover = m_ctx->hovered(item);
            if (active)
            {
                r.fillRoundRect(item, t.radiusSmall, ui::withAlpha(t.accent, 30));
                r.fillRoundRect(Rect{item.x, item.y + 9.0F, 3.0F, item.h - 18.0F}, 1.5F, t.accent);
            }
            else if (hover)
            {
                r.fillRoundRect(item, t.radiusSmall, t.panelAlt);
            }
            r.drawText(page.title(), item.x + 16.0F, y + (item.h - r.textHeight(13.0F)) / 2.0F, active || hover ? t.text : t.textDim, 13.0F);
            if (id == "temperatures")
            {
                // an alarm has to be noticeable from every page
                int hot = 0;
                bool critical = false;
                for (const auto& sensor : m_sensors.all())
                {
                    const auto status = sensor->visible() ? sensor->status() : SensorStatus::Normal;
                    hot += status == SensorStatus::Warning || status == SensorStatus::Critical ? 1 : 0;
                    critical = critical || status == SensorStatus::Critical;
                }
                if (hot > 0)
                {
                    const Color color = critical ? t.crit : t.warn;
                    const std::string count = std::to_string(hot);
                    ui::drawPill(r, item.right() - 10.0F - ui::pillWidth(r, count, 18.0F), y + 9.0F, 18.0F, count, color, ui::withAlpha(color, 40));
                }
            }
            if (id == "logging" && m_recorder.status().recording)
            {
                r.fillCircle(item.right() - 18.0F, item.y + item.h / 2.0F, 4.0F, m_monitoring ? t.crit : t.warn);
            }
            m_ctx->addHit(item, [this, id](const ui::MouseClick&) { selectPage(id); });
            y += step;
        }

        const Rect card{12.0F, m_height - 142.0F, w, 88.0F};
        ui::drawPanel(r, card, t);
        r.drawText("Monitoring", card.x + 14.0F, card.y + 14.0F, t.text, 13.0F);
        const Rect row{card.x, card.y, card.w, 44.0F};
        ui::toggle(*m_ctx, Rect{card.right() - 50.0F, card.y + 13.0F, 36.0F, 20.0F}, m_monitoring, m_ctx->hovered(row));
        m_ctx->addHit(row, [this](const ui::MouseClick&) { setMonitoring(!m_monitoring); });
        r.drawText(m_monitoring ? "Every " + interval(m_config.refreshIntervalMs) : "Paused", card.x + 14.0F, card.y + 42.0F, m_monitoring ? t.textDim : t.warn, 11.0F);
        r.drawText(std::string("Version ") + COMPUTER_CENTER_VERSION, card.x + 14.0F, card.y + 62.0F, t.textFaint, 11.0F);
        ui::button(*m_ctx, Rect{12.0F, m_height - 44.0F, w, 32.0F}, "Settings", ButtonKind::Secondary, [this] { m_settingsOpen = true; });
    }

    void App::renderHeader(const Rect& rect)
    {
        ui::Renderer& r = *m_renderer;
        const ui::Theme& t = m_theme;
        auto& page = *m_pages[m_current];
        float right = rect.right();
        const float y = rect.y + (rect.h - 32.0F) / 2.0F;
        auto actions = page.actions();
        for (auto it = actions.rbegin(); it != actions.rend(); ++it)
        {
            const float w = r.textWidth(it->label, 13.0F) + 26.0F;
            ui::button(*m_ctx, Rect{right - w, y, w, 32.0F}, it->label, ButtonKind::Secondary, it->run, 13.0F, it->enabled);
            right -= w + 8.0F;
        }
        if (page.hasCharts())
        {
            std::vector<std::string> labels;
            int active = -1;
            for (std::size_t i = 0; i < kRanges.size(); ++i)
            {
                labels.emplace_back(kRanges[i].label);
                active = kRanges[i].minutes == m_config.historyMinutes ? static_cast<int>(i) : active;
            }
            const float w = rect.w < 760.0F ? 252.0F : 300.0F;
            const Rect box{right - w, y, w, 32.0F};
            ui::segmented(*m_ctx, box, labels, active, [this](int index)
            {
                m_config.historyMinutes = kRanges[static_cast<std::size_t>(index)].minutes;
            });
            right = box.x - 8.0F;
        }
        const float baseline = std::round(rect.y + rect.h / 2.0F + 8.0F);
        const std::string title = page.title();
        r.drawText(title, rect.x, baseline - r.textAscent(22.0F), t.text, 22.0F);
        const float x = rect.x + r.textWidth(title, 22.0F) + 14.0F;
        auto summary = page.summary(t);
        while (!summary.empty() && x + ui::metaLineWidth(r, summary, 12.0F) > right - 12.0F)
        {
            summary.pop_back();
        }
        ui::drawMetaLine(r, x, baseline, summary, t.textFaint, 12.0F);
    }

    void App::renderStatusBar(const Rect& rect)
    {
        ui::Renderer& r = *m_renderer;
        const ui::Theme& t = m_theme;
        r.fillRect(rect, t.chrome);
        r.fillRect(Rect{rect.x, rect.y, rect.w, 1.0F}, t.borderSoft);
        const auto snapshot = m_state.system.latest();
        const float y = rect.y + (rect.h - r.textHeight(11.0F)) / 2.0F;
        char timing[64];
        std::snprintf(timing, sizeof(timing), "Reading takes %.1f ms", snapshot->sampleDurationMs);
        ui::drawTextRight(r, rect.right() - 16.0F, y, timing, t.textFaint, 11.0F);
        std::string text = m_message;
        Color color = t.text;
        if (text.empty() && !snapshot->errors.empty())
        {
            text = snapshot->errors.front();
            color = t.warn;
        }
        else if (text.empty())
        {
            text = !m_monitoring ? "Monitoring is paused" : (m_recorder.status().recording ? "Logging to a file on this computer" : "Data stay on this computer and are forgotten on exit");
            color = t.textFaint;
        }
        r.drawText(ui::fitText(r, text, rect.w - r.textWidth(timing, 11.0F) - 56.0F, 11.0F), rect.x + kPadding, y, color, 11.0F);
    }
}
