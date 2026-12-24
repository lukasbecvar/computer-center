#pragma once

#include <functional>
#include <string>
#include <thread>

namespace computer_center
{
    // lock file plus a local socket, a second start only asks the running instance to show its window
    class SingleInstance
    {
        public:
            explicit SingleInstance(const std::string& name);
            ~SingleInstance();
            SingleInstance(const SingleInstance&) = delete;
            SingleInstance& operator=(const SingleInstance&) = delete;
            // false when another instance is running
            [[nodiscard]] bool acquire();
            void notifyExisting() const;
            // calls the handler from a background thread for every further start
            void listen(std::function<void()> onShow);

        private:
            std::string m_lockPath;
            std::string m_socketPath;
            int m_lockFd = -1;
            int m_socketFd = -1;
            int m_stopFd = -1;
            std::thread m_listener;
    };
}
