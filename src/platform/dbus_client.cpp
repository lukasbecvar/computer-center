#include "platform/dbus_client.hpp"
#include "utils/logger.hpp"
#include <dbus/dbus.h>
#include <cstdint>
#include <memory>

namespace computer_center
{
    namespace
    {
        struct MessageDeleter
        {
            void operator()(DBusMessage* message) const { dbus_message_unref(message); }
        };
        using Message = std::unique_ptr<DBusMessage, MessageDeleter>;

        std::string fileUri(const std::string& path)
        {
            constexpr char digits[] = "0123456789ABCDEF";
            std::string uri = "file://";
            for (const char c : path)
            {
                const auto value = static_cast<unsigned char>(c);
                const bool plain = (value >= 'a' && value <= 'z') || (value >= 'A' && value <= 'Z') || (value >= '0' && value <= '9') || value == '/' || value == '-' || value == '_' || value == '.' || value == '~';
                if (plain)
                {
                    uri.push_back(c);
                }
                else
                {
                    uri.push_back('%');
                    uri.push_back(digits[value >> 4]);
                    uri.push_back(digits[value & 15]);
                }
            }
            return uri;
        }
    }

    DBusClient::~DBusClient()
    {
        if (m_connection != nullptr)
        {
            dbus_connection_close(m_connection);
            dbus_connection_unref(m_connection);
        }
    }

    bool DBusClient::connect()
    {
        const std::lock_guard<std::mutex> lock(m_mutex);
        if (m_connection != nullptr)
        {
            return true;
        }
        dbus_threads_init_default();
        DBusError error;
        dbus_error_init(&error);
        m_connection = dbus_bus_get_private(DBUS_BUS_SESSION, &error);
        if (m_connection == nullptr)
        {
            utils::logWarn(std::string("D-Bus session unavailable: ") + (error.message != nullptr ? error.message : "unknown error"));
            dbus_error_free(&error);
            return false;
        }
        dbus_connection_set_exit_on_disconnect(m_connection, FALSE);
        return true;
    }

    bool DBusClient::isConnected() const
    {
        const std::lock_guard<std::mutex> lock(m_mutex);
        return m_connection != nullptr && dbus_connection_get_is_connected(m_connection) != FALSE;
    }

    void DBusClient::discardIncoming()
    {
        dbus_connection_read_write(m_connection, 0);
        while (DBusMessage* message = dbus_connection_pop_message(m_connection))
        {
            dbus_message_unref(message);
        }
    }

    bool DBusClient::sendNotification(const std::string& title, const std::string& body, bool critical)
    {
        const std::lock_guard<std::mutex> lock(m_mutex);
        if (m_connection == nullptr)
        {
            return false;
        }
        discardIncoming();
        const Message message(dbus_message_new_method_call("org.freedesktop.Notifications", "/org/freedesktop/Notifications", "org.freedesktop.Notifications", "Notify"));
        if (!message)
        {
            return false;
        }
        const char* appName = "Computer Center";
        const dbus_uint32_t replaces = 0;
        const char* icon = "computer-center";
        const char* summary = title.c_str();
        const char* text = body.c_str();
        DBusMessageIter args;
        dbus_message_iter_init_append(message.get(), &args);
        dbus_message_iter_append_basic(&args, DBUS_TYPE_STRING, &appName);
        dbus_message_iter_append_basic(&args, DBUS_TYPE_UINT32, &replaces);
        dbus_message_iter_append_basic(&args, DBUS_TYPE_STRING, &icon);
        dbus_message_iter_append_basic(&args, DBUS_TYPE_STRING, &summary);
        dbus_message_iter_append_basic(&args, DBUS_TYPE_STRING, &text);
        DBusMessageIter actions;
        dbus_message_iter_open_container(&args, DBUS_TYPE_ARRAY, "s", &actions);
        dbus_message_iter_close_container(&args, &actions);
        DBusMessageIter hints;
        dbus_message_iter_open_container(&args, DBUS_TYPE_ARRAY, "{sv}", &hints);
        DBusMessageIter entry;
        dbus_message_iter_open_container(&hints, DBUS_TYPE_DICT_ENTRY, nullptr, &entry);
        const char* key = "urgency";
        dbus_message_iter_append_basic(&entry, DBUS_TYPE_STRING, &key);
        DBusMessageIter variant;
        dbus_message_iter_open_container(&entry, DBUS_TYPE_VARIANT, "y", &variant);
        const unsigned char level = critical ? 2 : 1;
        dbus_message_iter_append_basic(&variant, DBUS_TYPE_BYTE, &level);
        dbus_message_iter_close_container(&entry, &variant);
        dbus_message_iter_close_container(&hints, &entry);
        dbus_message_iter_close_container(&args, &hints);
        const dbus_int32_t timeout = 5000;
        dbus_message_iter_append_basic(&args, DBUS_TYPE_INT32, &timeout);
        dbus_message_set_no_reply(message.get(), TRUE);
        const bool sent = dbus_connection_send(m_connection, message.get(), nullptr) != FALSE;
        dbus_connection_flush(m_connection);
        return sent;
    }

    bool DBusClient::showInFileManager(const std::string& path)
    {
        const std::lock_guard<std::mutex> lock(m_mutex);
        if (m_connection == nullptr)
        {
            return false;
        }
        discardIncoming();
        const Message message(dbus_message_new_method_call("org.freedesktop.FileManager1", "/org/freedesktop/FileManager1", "org.freedesktop.FileManager1", "ShowItems"));
        if (!message)
        {
            return false;
        }
        const std::string uri = fileUri(path);
        const char* uriText = uri.c_str();
        const char* startupId = "";
        DBusMessageIter args;
        dbus_message_iter_init_append(message.get(), &args);
        DBusMessageIter list;
        dbus_message_iter_open_container(&args, DBUS_TYPE_ARRAY, "s", &list);
        dbus_message_iter_append_basic(&list, DBUS_TYPE_STRING, &uriText);
        dbus_message_iter_close_container(&args, &list);
        dbus_message_iter_append_basic(&args, DBUS_TYPE_STRING, &startupId);
        DBusError error;
        dbus_error_init(&error);
        const Message reply(dbus_connection_send_with_reply_and_block(m_connection, message.get(), 10000, &error));
        if (!reply)
        {
            utils::logWarn(std::string("file manager: ") + (error.message != nullptr ? error.message : "no reply"));
            dbus_error_free(&error);
            return false;
        }
        return true;
    }
}
