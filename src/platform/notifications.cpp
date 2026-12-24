#include "platform/notifications.hpp"
#include "platform/dbus_client.hpp"
#include "utils/logger.hpp"

namespace computer_center
{
    void NotificationService::notify(const std::string& title, const std::string& body, const std::string& urgency)
    {
        if (!m_enabled)
        {
            return;
        }
        if (m_dbus && m_dbus->isConnected())
        {
            m_dbus->sendNotification(title, body, urgency == "critical");
        }
        else
        {
            Logger::instance().info("Notification (no DBus): " + title + " - " + body);
        }
    }
}
