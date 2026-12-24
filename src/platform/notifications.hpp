#pragma once
#include <atomic>
#include <string>

namespace computer_center
{
    class DBusClient;
    class NotificationService
    {
        public:
            explicit NotificationService(DBusClient* dbus = nullptr): m_dbus(dbus) {}
            virtual ~NotificationService() = default;
            void setDbus(DBusClient* d) { m_dbus = d; }
            void setEnabled(bool e) { m_enabled = e; }
            bool enabled() const { return m_enabled; }
            virtual void notify(const std::string& title, const std::string& body, const std::string& urgency = "normal");

        private:
            DBusClient* m_dbus = nullptr;
            std::atomic<bool> m_enabled{true};
    };
}
