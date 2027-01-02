#include "pages/disks/tab.hpp"
#include <algorithm>
#include <array>

namespace computer_center::pages
{
    namespace
    {
        // disk scan; its views are offered only once there is something to show
        class UsageTab final : public DiskTab
        {
            public:
                explicit UsageTab(Services& services): DiskTab(services), m_scan(services),
                      m_views{makeFoldersView(services, m_scan), makeLargeFilesView(services, m_scan), makeFileTypesView(services, m_scan)} {}
                void onHide() override { m_scan.blur(); }

                bool onEvent(const SDL_Event& event) override
                {
                    if (m_scan.onEvent(event))
                    {
                        return true;
                    }
                    if (!m_scan.showsResult())
                    {
                        return false;
                    }
                    if (m_views[m_view]->onEvent(event))
                    {
                        return true;
                    }
                    if (event.type == SDL_EVENT_KEY_DOWN && event.key.key == SDLK_ESCAPE)
                    {
                        m_scan.showPlaces();
                        return true;
                    }
                    return false;
                }

                bool step(bool back) override
                {
                    if (!m_scan.showsResult() || (back ? m_view == 0 : m_view + 1 == m_views.size()))
                    {
                        return false;
                    }
                    m_view = back ? m_view - 1 : m_view + 1;
                    return true;
                }

                void render(ui::UiContext& ctx, const ui::Rect& rect) override
                {
                    const auto body = m_scan.render(ctx, rect);
                    if (!body.has_value())
                    {
                        return;
                    }
                    // another folder starts with the overview, a rescan keeps the view
                    if (const auto& root = m_scan.result()->root; root != m_root)
                    {
                        m_root = root;
                        m_view = 0;
                    }
                    constexpr float kMenu = 32.0F;
                    constexpr float kGap = 12.0F;
                    ui::segmented(ctx, ui::Rect{body->x, body->y, std::min(body->w, 330.0F), kMenu}, {"Folders", "Large files", "File types"}, static_cast<int>(m_view), [this](int index) { m_view = static_cast<std::size_t>(index); });
                    m_views[m_view]->render(ctx, ui::Rect{body->x, body->y + kMenu + kGap, body->w, body->h - kMenu - kGap});
                }

            private:
                ScanView m_scan; // before the views, which refer to it
                std::array<std::unique_ptr<DiskTab>, 3> m_views;
                std::size_t m_view = 0;
                std::string m_root;
        };
    }

    std::unique_ptr<DiskTab> makeDiskUsageTab(Services& services)
    {
        return std::make_unique<UsageTab>(services);
    }
}
