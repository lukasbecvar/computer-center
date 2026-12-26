#pragma once

#include "ui/context.hpp"
#include "ui/widgets.hpp"
#include <SDL3/SDL_events.h>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace computer_center::pages
{
    struct Services;

    struct HeaderAction
    {
        std::string label;
        std::function<void()> run;
        bool enabled = true;
    };

    // one module of the application, window, header, navigation and errors are handled outside so a page can be removed alone
    class Page
    {
        public:
            explicit Page(Services& services): m_services(services) {}
            virtual ~Page() = default;
            Page(const Page&) = delete;
            Page& operator=(const Page&) = delete;
            [[nodiscard]] virtual const char* id() const = 0; // used in the configuration
            [[nodiscard]] virtual const char* title() const = 0;
            virtual void render(ui::UiContext& ctx, const ui::Rect& rect) = 0;
            // keyboard and text events; true when handled
            virtual bool onEvent(const SDL_Event&) { return false; }
            virtual void onShow() {}
            virtual void onHide() {}
            virtual void onRefresh() {} // F5
            // short facts next to the title
            [[nodiscard]] virtual ui::TextParts summary(const ui::Theme&) const { return {}; }
            [[nodiscard]] virtual std::vector<HeaderAction> actions() { return {}; }
            // shows the shared chart range in the header
            [[nodiscard]] virtual bool hasCharts() const { return false; }

        protected:
            Services& m_services;
    };

    [[nodiscard]] std::unique_ptr<Page> makeDashboardPage(Services& services);
    [[nodiscard]] std::unique_ptr<Page> makeCpuPage(Services& services);
    [[nodiscard]] std::unique_ptr<Page> makeMemoryPage(Services& services);
    [[nodiscard]] std::unique_ptr<Page> makeGpuPage(Services& services);
    [[nodiscard]] std::unique_ptr<Page> makeNetworkPage(Services& services);
    [[nodiscard]] std::unique_ptr<Page> makeDisksPage(Services& services);
    [[nodiscard]] std::unique_ptr<Page> makeTemperaturesPage(Services& services);
    [[nodiscard]] std::unique_ptr<Page> makeLoggingPage(Services& services);
    [[nodiscard]] std::unique_ptr<Page> makeHardwarePage(Services& services);
    [[nodiscard]] std::unique_ptr<Page> makeSystemPage(Services& services);
    [[nodiscard]] std::unique_ptr<Page> makeJournalPage(Services& services);
}
