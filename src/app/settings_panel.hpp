#pragma once

#include "app/config.hpp"
#include "ui/context.hpp"
#include <functional>
#include <string>
#include <utility>
#include <vector>

namespace computer_center
{
    // modal settings; changes apply at once
    class SettingsPanel
    {
        public:
            struct Host
            {
                AppConfig& config;
                std::vector<std::pair<std::string, std::string>> pages; // id and title
                std::function<void()> onChange;
                std::function<void()> onClose;
                bool trayAvailable = false;
                bool dbusAvailable = false;
            };
            void render(ui::UiContext& ctx, const ui::Rect& window, const Host& host);

        private:
            ui::ScrollState m_scroll;
    };
}
