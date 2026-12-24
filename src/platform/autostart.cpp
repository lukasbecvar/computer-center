#include "platform/autostart.hpp"
#include "utils/logger.hpp"
#include <cstdlib>
#include <filesystem>
#include <fstream>

namespace computer_center
{
    namespace fs = std::filesystem;

    std::string Autostart::desktopFilePath()
    {
        const char* xdg = std::getenv("XDG_CONFIG_HOME");
        std::string base;
        if (xdg && *xdg)
        {
            base = xdg;
        }
        else
        {
            const char* home = std::getenv("HOME");
            base = (home && *home) ? (std::string(home) + "/.config") : "/tmp";
        }
        return base + "/autostart/computer-center.desktop";
    }

    bool Autostart::isEnabled()
    {
        std::error_code ec;
        return fs::exists(desktopFilePath(), ec);
    }

    bool Autostart::enable(const std::string& execPath)
    {
        try
        {
            auto path = desktopFilePath();
            fs::create_directories(fs::path(path).parent_path());
            std::ofstream out(path, std::ios::trunc);
            if (!out.is_open())
            {
                Logger::instance().error("cannot write " + path);
                return false;
            }
            out << "[Desktop Entry]\n";
            out << "Type=Application\n";
            out << "Name=Computer Center\n";
            out << "Comment=System overview, sensors and disk analysis\n";
            // quoted because the path may contain spaces
            std::string quoted;
            for (const char c : execPath)
            {
                if (c == '"' || c == '\\' || c == '`' || c == '$')
                {
                    quoted += "\\\\";
                }
                quoted += c == '%' ? "%%" : std::string(1, c);
            }
            out << "Exec=\"" << quoted << "\" --minimized\n";
            out << "Icon=computer-center\n";
            out << "Terminal=false\n";
            out << "X-GNOME-Autostart-enabled=true\n";
            out << "Categories=System;Monitor;\n";
            out.close();
            Logger::instance().info("autostart enabled: " + path);
            return true;
        }
        catch (const std::exception& e)
        {
            Logger::instance().error(std::string("cannot enable autostart: ") + e.what());
            return false;
        }
    }

    bool Autostart::disable()
    {
        const auto path = desktopFilePath();
        std::error_code error;
        fs::remove(path, error);
        if (error)
        {
            Logger::instance().error("cannot remove " + path + ": " + error.message());
            return false;
        }
        Logger::instance().info("autostart disabled");
        return true;
    }
}
