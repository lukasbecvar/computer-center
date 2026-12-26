#pragma once

#include "app/cli.hpp"
#include "app/config.hpp"
#include "app/sampler.hpp"
#include "app/settings_panel.hpp"
#include "app/state.hpp"
#include "pages/page.hpp"
#include "pages/services.hpp"
#include "platform/dbus_client.hpp"
#include "platform/notifications.hpp"
#include "platform/single_instance.hpp"
#include "platform/tray.hpp"
#include "platform/worker.hpp"
#include "recording/recorder.hpp"
#include "sensors/alarm_manager.hpp"
#include "sensors/sensor_manager.hpp"
#include "sensors/sensor_monitor.hpp"
#include "ui/context.hpp"
#include "ui/renderer.hpp"
#include "ui/theme.hpp"
#include <SDL3/SDL.h>
#include <atomic>
#include <memory>
#include <string>
#include <vector>

namespace computer_center
{
    // window, navigation and lifetime of everything else
    class App
    {
        public:
            App();
            ~App();
            App(const App&) = delete;
            App& operator=(const App&) = delete;
            int run(const CliOptions& options);

        private:
            // requests of other threads, delivered as SDL events
            enum class Request : int
            {
                Redraw,
                ShowWindow,
                ToggleWindow,
                ToggleMonitoring,
                ToggleAutostart,
                ToggleLogging,
                ShowTemperatures,
                Quit
            };

            bool createWindow(const CliOptions& options);
            void loop();
            void post(Request request) const;
            void wake();
            void handleEvent(const SDL_Event& event);
            void handleKey(const SDL_Event& event);
            void handleRequest(Request request);
            void applyConfig();
            void applySampling();
            void saveConfig();
            void configChanged();
            void startTray();
            void showWindow(bool visible);
            void updateVisibility();
            void requestClose();
            void toggleMaximized();
            void setMonitoring(bool enabled);
            void setLogging(bool enabled);
            void selectPage(const std::string& id);
            void switchToVisiblePage(int index);
            void setMessage(const std::string& message);
            void takeScreenshot(const std::string& path);
            [[nodiscard]] bool pageVisible(const pages::Page& page) const { return !m_config.hiddenPages.contains(page.id()); }
            [[nodiscard]] float sidebarWidth() const;

            void render();
            void renderTitleBar();
            void renderSidebar();
            void renderHeader(const ui::Rect& rect);
            void renderPage(const ui::Rect& rect);
            void renderStatusBar(const ui::Rect& rect);
            void updateCursor();

            AppConfig m_config;
            std::string m_configPath;
            std::string m_executable;
            AppState m_state;
            DBusClient m_dbus;
            NotificationService m_notifications;
            AlarmManager m_alarms;
            SensorManager m_sensors;
            std::shared_ptr<std::atomic<bool>> m_quitting = std::make_shared<std::atomic<bool>>(false);
            std::atomic<bool> m_redrawPending{false};
            Uint32 m_eventType = 0;

            SDL_Window* m_window = nullptr;
            SDL_Renderer* m_sdlRenderer = nullptr;
            SDL_Cursor* m_cursorDefault = nullptr;
            SDL_Cursor* m_cursorPointer = nullptr;
            bool m_pointerShown = false;
            ui::Theme m_theme;
            std::unique_ptr<ui::Renderer> m_renderer;
            std::unique_ptr<ui::UiContext> m_ctx;
            float m_width = 0.0F;
            float m_height = 0.0F;
            bool m_running = true;
            bool m_dirty = true;
            bool m_windowVisible = false;
            bool m_maximized = false;
            bool m_screenshotMode = false;
            std::atomic<bool> m_windowShown{false}; // read by the tray thread
            std::atomic<bool> m_monitoring{true}; // likewise
            std::atomic<bool> m_autostart{false}; // likewise

            SettingsPanel m_settings;
            bool m_settingsOpen = false;
            std::string m_message;
            Uint64 m_messageUntil = 0;

            // threads below use what is declared above, destruction runs in reverse
            std::unique_ptr<pages::Facts> m_facts;
            std::unique_ptr<pages::Services> m_services;
            std::vector<std::unique_ptr<pages::Page>> m_pages;
            std::size_t m_current = 0;
            Worker m_worker;
            Worker m_privileged;
            SensorMonitor m_monitor;
            Sampler m_sampler;
            Recorder m_recorder;
            Tray m_tray;
            std::unique_ptr<SingleInstance> m_instance;
    };
}
