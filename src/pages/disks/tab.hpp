#pragma once

#include "pages/page.hpp"
#include "pages/services.hpp"
#include "storage/scanner.hpp"
#include "ui/text_field.hpp"
#include <memory>
#include <optional>
#include <string>

namespace computer_center::pages
{
    // one tab of the disks page
    class DiskTab
    {
        public:
            explicit DiskTab(Services& services): m_services(services) {}
            virtual ~DiskTab() = default;
            DiskTab(const DiskTab&) = delete;
            DiskTab& operator=(const DiskTab&) = delete;
            virtual void render(ui::UiContext& ctx, const ui::Rect& rect) = 0;
            virtual bool onEvent(const SDL_Event&) { return false; }
            virtual void onHide() {}
            // Ctrl+Tab inside the tab, false when there is no further view
            virtual bool step(bool) { return false; }

        protected:
            Services& m_services;
    };

    // disk scan shared by the views of the usage tab
    class ScanView
    {
        public:
            explicit ScanView(Services& services);
            // draws the folder selection, progress or error, returns the area for the results or nothing while there are none
            [[nodiscard]] std::optional<ui::Rect> render(ui::UiContext& ctx, const ui::Rect& rect);
            bool onEvent(const SDL_Event& event);
            void blur() { m_path.blur(); }
            void showPlaces() { m_choosing = true; }
            [[nodiscard]] bool showsResult() const { return !m_choosing && !m_scanner.running() && result() != nullptr; }
            void start(const std::string& path);
            [[nodiscard]] std::shared_ptr<const storage::ScanResult> result() const { return m_scanner.result(); }

        private:
            void renderChooser(ui::UiContext& ctx, const ui::Rect& rect);
            void renderProgress(ui::UiContext& ctx, const ui::Rect& rect);
            Services& m_services;
            storage::Scanner m_scanner;
            ui::TextField m_path;
            bool m_choosing = true;
            ui::ScrollState m_scroll;
    };

    [[nodiscard]] std::unique_ptr<DiskTab> makeDiskOverviewTab(Services& services);
    [[nodiscard]] std::unique_ptr<DiskTab> makeDiskUsageTab(Services& services);
    [[nodiscard]] std::unique_ptr<DiskTab> makeFoldersView(Services& services, ScanView& scan);
    [[nodiscard]] std::unique_ptr<DiskTab> makeLargeFilesView(Services& services, ScanView& scan);
    [[nodiscard]] std::unique_ptr<DiskTab> makeFileTypesView(Services& services, ScanView& scan);
    [[nodiscard]] std::unique_ptr<DiskTab> makeSmartTab(Services& services);
}
