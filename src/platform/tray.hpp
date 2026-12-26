#pragma once

#include <atomic>
#include <chrono>
#include <functional>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

struct DBusConnection;
struct DBusMessage;

namespace computer_center
{
    // StatusNotifierItem with a dbusmenu, served from its own thread and connection
    class Tray
    {
        public:
            // called on the tray thread
            struct Callbacks
            {
                std::function<void()> onToggleWindow;
                std::function<void()> onToggleMonitoring;
                std::function<void()> onToggleAutostart;
                std::function<void()> onToggleLogging;
                std::function<void()> onExit;
                std::function<void()> onShowReadings;
                std::function<bool()> isWindowVisible;
                std::function<bool()> isMonitoring;
                std::function<bool()> isAutostart;
                std::function<bool()> isLogging;
                std::function<std::vector<std::string>()> readings; // current values, shown on top of the menu
            };
            Tray() = default;
            ~Tray();
            Tray(const Tray&) = delete;
            Tray& operator=(const Tray&) = delete;
            void start(Callbacks callbacks);
            void stop();
            // true while a desktop tray shows the icon; without one the window must not hide
            [[nodiscard]] bool isAvailable() const { return m_registered.load(); }
            void setTooltip(const std::string& text);
            // menu labels depend on the state of the application
            void refreshMenu() { m_menuChanged = true; }

        private:
            void run();
            void registerItem();
            void handle(DBusMessage* message);
            void replyProperty(DBusMessage* message, bool all);
            void replyMenuLayout(DBusMessage* message);
            void replyMenuProperties(DBusMessage* message);
            void onMenuClicked(int id) const;
            void emitSignals();
            void updateReadings();
            DBusConnection* m_connection = nullptr;
            Callbacks m_callbacks;
            std::thread m_thread;
            std::atomic<bool> m_stop{false};
            std::atomic<bool> m_registered{false};
            std::atomic<bool> m_menuChanged{false};
            std::atomic<bool> m_tooltipChanged{false};
            std::mutex m_mutex;
            std::string m_tooltip;
            std::string m_serviceName;
            std::string m_iconName;
            unsigned m_menuRevision = 1;
            // used by the tray thread only
            std::vector<std::string> m_shownReadings;
            std::chrono::steady_clock::time_point m_menuUsed{};
            std::chrono::steady_clock::time_point m_readingsChecked{};
    };
}
