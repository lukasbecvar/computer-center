#pragma once

#include <mutex>
#include <string>
#include <vector>

struct DBusConnection;

namespace computer_center
{
    // private session bus connection for outgoing calls, thread safe; the tray has its own, so neither steals messages
    class DBusClient
    {
        public:
            DBusClient() = default;
            ~DBusClient();
            DBusClient(const DBusClient&) = delete;
            DBusClient& operator=(const DBusClient&) = delete;
            bool connect();
            [[nodiscard]] bool isConnected() const;
            bool sendNotification(const std::string& title, const std::string& body, bool critical);
            // asks the file manager to open the folder with the file selected
            bool showInFileManager(const std::string& path);

        private:
            void discardIncoming();
            mutable std::mutex m_mutex;
            DBusConnection* m_connection = nullptr;
    };
}
