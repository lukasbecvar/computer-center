#include "pages/services.hpp"
#include "platform/process.hpp"
#include "utils/logger.hpp"
#include <filesystem>

namespace computer_center::pages
{
    void Facts::refreshHardware()
    {
        m_worker.post([data = m_data, wake = m_wake]
        {
            data->hardware.set(sysinfo::readHardware());
            wake();
        });
    }

    void Facts::refreshOs()
    {
        m_worker.post([data = m_data, wake = m_wake]
        {
            data->os.set(sysinfo::readOs());
            wake();
        });
    }

    void Facts::refreshDisksAfter(std::chrono::seconds age)
    {
        const auto now = Clock::now();
        if (m_disksAt != Clock::time_point{} && now - m_disksAt < age)
        {
            return;
        }
        m_disksAt = now;
        m_worker.post([data = m_data, wake = m_wake]
        {
            data->disks.set(storage::listDisks());
            wake();
        });
    }

    void Facts::refreshLinksAfter(std::chrono::seconds age)
    {
        const auto now = Clock::now();
        if (m_linksAt != Clock::time_point{} && now - m_linksAt < age)
        {
            return;
        }
        m_linksAt = now;
        m_worker.post([data = m_data, wake = m_wake]
        {
            data->links.set(sysinfo::readNetworkLinks());
            wake();
        });
    }

    void Facts::refreshBatteriesAfter(std::chrono::seconds age)
    {
        const auto now = Clock::now();
        if (m_batteriesAt != Clock::time_point{} && now - m_batteriesAt < age)
        {
            return;
        }
        m_batteriesAt = now;
        m_worker.post([data = m_data, wake = m_wake]
        {
            data->batteries.set(sysinfo::readBatteries());
            wake();
        });
    }

    void Services::showInFileManager(const std::string& path) const
    {
        worker.post([path, &client = dbus]
        {
            std::error_code error;
            if (!std::filesystem::exists(std::filesystem::symlink_status(path, error)))
            {
                utils::logWarn("cannot open " + path + ": it no longer exists");
                return;
            }
            if (client.showInFileManager(path))
            {
                return;
            }
            const bool directory = std::filesystem::is_directory(path, error);
            const std::string folder = directory ? path : std::filesystem::path(path).parent_path().string();
            if (const auto program = findProgram("xdg-open"); program.empty() || !launchDetached({program, folder}))
            {
                utils::logWarn("no file manager available");
            }
        });
        message("Opening " + path);
    }
}
