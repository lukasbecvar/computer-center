#include "platform/single_instance.hpp"
#include "utils/fs.hpp"
#include "utils/logger.hpp"
#include <array>
#include <cerrno>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <poll.h>
#include <sys/eventfd.h>
#include <sys/file.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

namespace computer_center
{
    namespace
    {
        bool fillAddress(const std::string& path, sockaddr_un& address)
        {
            address = {};
            address.sun_family = AF_UNIX;
            if (path.size() >= sizeof(address.sun_path))
            {
                return false;
            }
            std::memcpy(address.sun_path, path.c_str(), path.size() + 1);
            return true;
        }
    }

    SingleInstance::SingleInstance(const std::string& name)
    {
        const char* runtime = std::getenv("XDG_RUNTIME_DIR");
        const std::string directory = runtime != nullptr && *runtime != '\0' ? runtime : utils::xdgDataDir();
        std::string error;
        (void)utils::ensureDirectory(directory, error);
        m_lockPath = directory + "/" + name + ".lock";
        m_socketPath = directory + "/" + name + ".sock";
    }

    SingleInstance::~SingleInstance()
    {
        if (m_listener.joinable())
        {
            const std::uint64_t one = 1;
            (void)!::write(m_stopFd, &one, sizeof(one));
            m_listener.join();
            ::unlink(m_socketPath.c_str());
        }
        for (const int fd : {m_socketFd, m_stopFd, m_lockFd})
        {
            if (fd >= 0)
            {
                ::close(fd);
            }
        }
    }

    bool SingleInstance::acquire()
    {
        m_lockFd = ::open(m_lockPath.c_str(), O_RDWR | O_CREAT | O_CLOEXEC, 0600);
        if (m_lockFd < 0)
        {
            utils::logWarn("cannot open the lock file: " + std::string(std::strerror(errno)));
            return true; // better two instances than none
        }
        return ::flock(m_lockFd, LOCK_EX | LOCK_NB) == 0;
    }

    void SingleInstance::notifyExisting() const
    {
        sockaddr_un address{};
        const int fd = ::socket(AF_UNIX, SOCK_DGRAM | SOCK_CLOEXEC, 0);
        if (fd >= 0 && fillAddress(m_socketPath, address))
        {
            (void)::sendto(fd, "show", 4, MSG_DONTWAIT, reinterpret_cast<const sockaddr*>(&address), sizeof(address));
        }
        if (fd >= 0)
        {
            ::close(fd);
        }
    }

    void SingleInstance::listen(std::function<void()> onShow)
    {
        sockaddr_un address{};
        if (m_lockFd < 0 || !fillAddress(m_socketPath, address))
        {
            return;
        }
        m_socketFd = ::socket(AF_UNIX, SOCK_DGRAM | SOCK_CLOEXEC, 0);
        m_stopFd = ::eventfd(0, EFD_CLOEXEC);
        ::unlink(m_socketPath.c_str()); // left over after a crash; we hold the lock
        if (m_socketFd < 0 || m_stopFd < 0 || ::bind(m_socketFd, reinterpret_cast<const sockaddr*>(&address), sizeof(address)) != 0)
        {
            utils::logWarn("cannot listen for further starts: " + std::string(std::strerror(errno)));
            return;
        }
        m_listener = std::thread([this, handler = std::move(onShow)]
        {
            std::array<pollfd, 2> fds{pollfd{m_socketFd, POLLIN, 0}, pollfd{m_stopFd, POLLIN, 0}};
            while (true)
            {
                if (::poll(fds.data(), fds.size(), -1) < 0)
                {
                    if (errno == EINTR)
                    {
                        continue;
                    }
                    return;
                }
                if (fds[1].revents != 0)
                {
                    return;
                }
                std::array<char, 16> buffer{};
                if (::recv(m_socketFd, buffer.data(), buffer.size(), 0) > 0)
                {
                    handler();
                }
            }
        });
    }
}
