#include "pages/disks/tab.hpp"
#include "utils/format.hpp"
#include <array>

namespace computer_center::pages
{
    namespace
    {
        class DisksPage final : public Page
        {
            public:
                explicit DisksPage(Services& services): Page(services), m_scan(services),
                      m_tabs{makeDiskOverviewTab(services), makeDiskUsageTab(services, m_scan), makeLargeFilesTab(services, m_scan), makeFileTypesTab(services, m_scan), makeSmartTab(services)} {}
                const char* id() const override { return "disks"; }
                const char* title() const override { return "Disks"; }
                bool hasCharts() const override { return m_tab == 0; }
                void onShow() override { m_services.facts.refreshDisksAfter(std::chrono::seconds(2)); }
                void onRefresh() override { m_services.facts.refreshDisksAfter(std::chrono::seconds(0)); }
                void onHide() override { m_tabs[m_tab]->onHide(); }

                bool onEvent(const SDL_Event& event) override
                {
                    if (m_tabs[m_tab]->onEvent(event))
                    {
                        return true;
                    }
                    if (event.type == SDL_EVENT_KEY_DOWN && event.key.key == SDLK_TAB && (event.key.mod & SDL_KMOD_CTRL) != 0)
                    {
                        const std::size_t step = (event.key.mod & SDL_KMOD_SHIFT) != 0 ? m_tabs.size() - 1 : 1;
                        select((m_tab + step) % m_tabs.size());
                        return true;
                    }
                    return false;
                }

                ui::TextParts summary(const ui::Theme& t) const override
                {
                    const auto disks = m_services.facts.disks();
                    if (disks == nullptr)
                    {
                        return {};
                    }
                    std::uint64_t total = 0;
                    for (const auto& disk : *disks)
                    {
                        total += disk.sizeBytes;
                    }
                    return {{std::to_string(disks->size()) + (disks->size() == 1 ? " disk" : " disks"), t.textDim}, {utils::formatBytes(total), t.textDim}};
                }

                void render(ui::UiContext& ctx, const ui::Rect& rect) override
                {
                    m_services.facts.refreshDisksAfter(std::chrono::seconds(10));
                    ui::tabBar(ctx, ui::Rect{rect.x, rect.y, rect.w, 36.0F}, {"Overview", "Usage", "Large files", "File types", "SMART"}, static_cast<int>(m_tab), [this](int index) { select(static_cast<std::size_t>(index)); });
                    m_tabs[m_tab]->render(ctx, ui::Rect{rect.x, rect.y + 50.0F, rect.w, rect.h - 50.0F});
                }

            private:
                void select(std::size_t index)
                {
                    m_tabs[m_tab]->onHide();
                    m_tab = index;
                }

                ScanView m_scan; // before the tabs, which refer to it
                std::array<std::unique_ptr<DiskTab>, 5> m_tabs;
                std::size_t m_tab = 0;
        };
    }

    std::unique_ptr<Page> makeDisksPage(Services& services)
    {
        return std::make_unique<DisksPage>(services);
    }
}
