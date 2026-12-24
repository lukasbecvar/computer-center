#include "sysinfo/system.hpp"
#include "utils/format.hpp"
#include "utils/fs.hpp"
#include "utils/parse.hpp"
#include "utils/system_info.hpp"
#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <sys/utsname.h>

namespace computer_center::sysinfo
{
    namespace fs = std::filesystem;

    namespace
    {
        std::string environment(const char* name)
        {
            const char* value = std::getenv(name);
            return value != nullptr ? value : "";
        }

        std::string osReleaseValue(std::string_view content, std::string_view key)
        {
            while (!content.empty())
            {
                const auto line = utils::nextLine(content);
                if (line.size() > key.size() && line.starts_with(key) && line[key.size()] == '=')
                {
                    auto value = utils::trim(line.substr(key.size() + 1));
                    if (value.size() >= 2 && (value.front() == '"' || value.front() == '\'') && value.back() == value.front())
                    {
                        value = value.substr(1, value.size() - 2);
                    }
                    return std::string(value);
                }
            }
            return {};
        }

        std::optional<bool> readSecureBoot(const Roots& roots)
        {
            const auto content = utils::readFile(roots.sys + "/firmware/efi/efivars/SecureBoot-8be4df61-93ca-11d2-aa0d-00e098032b8c", 64);
            // four bytes of attributes, then the value
            return content.has_value() && content->size() >= 5 ? std::optional<bool>((*content)[4] == 1) : std::nullopt;
        }

        std::string readDesktop()
        {
            std::string desktop = environment("XDG_CURRENT_DESKTOP");
            std::replace(desktop.begin(), desktop.end(), ':', ' ');
            if (desktop == "KDE")
            {
                const std::string version = environment("KDE_SESSION_VERSION");
                return version.empty() ? "KDE Plasma" : "KDE Plasma " + version;
            }
            return desktop.empty() ? environment("DESKTOP_SESSION") : desktop;
        }

        std::string readSession()
        {
            const std::string type = environment("XDG_SESSION_TYPE");
            if (type == "wayland" || (type.empty() && !environment("WAYLAND_DISPLAY").empty()))
            {
                return "Wayland";
            }
            if (type == "x11" || (type.empty() && !environment("DISPLAY").empty()))
            {
                return "X11";
            }
            return type;
        }

        std::string readTimezone(const Roots& roots)
        {
            const auto target = utils::readSymlink(roots.etc + "/localtime");
            if (target.has_value())
            {
                constexpr std::string_view marker = "zoneinfo/";
                if (const auto position = target->find(marker); position != std::string::npos)
                {
                    return target->substr(position + marker.size());
                }
            }
            return utils::readTrimmedFile(roots.etc + "/timezone").value_or("");
        }

        std::string countPackages()
        {
            // dpkg keeps one .list file per installed package
            std::error_code error;
            std::size_t count = 0;
            for (fs::directory_iterator it("/var/lib/dpkg/info", error), end; !error && it != end; it.increment(error))
            {
                count += it->path().extension() == ".list" ? 1 : 0;
            }
            if (count > 0)
            {
                return std::to_string(count) + " (dpkg)";
            }
            for (fs::directory_iterator it("/var/lib/pacman/local", error), end; !error && it != end; it.increment(error))
            {
                count += it->is_directory(error) ? 1 : 0;
            }
            return count > 0 ? std::to_string(count) + " (pacman)" : "";
        }

        std::string value(const std::string& text)
        {
            return text.empty() ? "N/A" : text;
        }

        std::string joined(std::initializer_list<std::string> parts)
        {
            std::string result;
            for (const auto& part : parts)
            {
                if (!part.empty())
                {
                    result += (result.empty() ? "" : " ") + part;
                }
            }
            return result;
        }
    }

    OsInfo readOs(const Roots& roots)
    {
        OsInfo os;
        const std::string release = utils::readFile(roots.etc + "/os-release", 256U * 1024U).value_or("");
        os.distro = osReleaseValue(release, "PRETTY_NAME");
        if (os.distro.empty())
        {
            os.distro = osReleaseValue(release, "NAME");
        }
        os.distroId = osReleaseValue(release, "ID");
        struct utsname names {};
        if (::uname(&names) == 0)
        {
            os.kernel = names.release;
            os.kernelBuild = names.version;
            os.architecture = names.machine;
            os.hostname = names.nodename;
        }
        os.firmware = utils::pathExists(roots.sys + "/firmware/efi") ? "UEFI" : "BIOS";
        os.secureBoot = readSecureBoot(roots);
        os.init = utils::readTrimmedFile(roots.proc + "/1/comm").value_or("");
        os.desktop = readDesktop();
        os.session = readSession();
        os.shell = environment("SHELL");
        for (const char* name : {"LC_ALL", "LC_MESSAGES", "LANG"})
        {
            if (os.locale = environment(name); !os.locale.empty())
            {
                break;
            }
        }
        os.timezone = readTimezone(roots);
        os.kernelParameters = utils::readTrimmedFile(roots.proc + "/cmdline").value_or("");
        const std::string modules = utils::readFile(roots.proc + "/modules").value_or("");
        os.modules = static_cast<std::size_t>(std::count(modules.begin(), modules.end(), '\n'));
        os.packages = countPackages();
        os.bootTime = utils::readBootTimeEpoch();
        return os;
    }

    std::string buildReport(const OsInfo& os, const HardwareInfo& hardware, const std::vector<MemoryModule>& modules, const std::vector<std::pair<std::string, std::string>>& disks, double uptimeSeconds)
    {
        std::string out = "Computer Center report\n\n";
        const auto line = [&out](const std::string& key, const std::string& text) { out += utils::padRight(key + ":", 18) + " " + value(text) + "\n"; };
        out += "System\n------\n";
        line("Distribution", os.distro);
        line("Kernel", joined({os.kernel, os.architecture}));
        line("Firmware", os.firmware + (os.secureBoot.has_value() ? (*os.secureBoot ? ", Secure Boot on" : ", Secure Boot off") : ""));
        line("Desktop", (os.desktop.empty() ? "N/A" : os.desktop) + (os.session.empty() ? "" : " (" + os.session + ")"));
        line("Shell", os.shell);
        line("Locale", os.locale);
        line("Uptime", utils::formatUptime(uptimeSeconds));
        out += "\nHardware\n--------\n";
        line("Computer", joined({hardware.board.systemVendor, hardware.board.systemName, hardware.board.systemVersion}));
        line("Board", joined({hardware.board.boardVendor, hardware.board.boardName}));
        line("BIOS", joined({hardware.board.biosVendor, hardware.board.biosVersion, hardware.board.biosDate}));
        line("CPU", hardware.cpu.model + " (" + std::to_string(hardware.cpu.cores) + " cores, " + std::to_string(hardware.cpu.threads) + " threads)");
        line("Memory", utils::formatBytes(hardware.memoryBytes));
        for (const auto& module : modules)
        {
            if (!module.empty())
            {
                line("  " + module.locator, joined({module.size, module.type, module.configuredSpeed.empty() ? module.speed : module.configuredSpeed, module.manufacturer, module.partNumber}));
            }
        }
        for (const auto& gpu : hardware.gpus)
        {
            line("GPU", gpu.name + (gpu.driver.empty() ? "" : " (" + joined({gpu.driver, gpu.driverVersion}) + ")"));
        }
        for (const auto& [name, description] : disks)
        {
            line("Disk " + name, description);
        }
        for (const auto& device : hardware.pci)
        {
            // network adapters are what people ask about most often
            if (device.classId >> 16 == 0x02)
            {
                line("Network", device.vendor + " " + device.device + (device.driver.empty() ? "" : " (" + device.driver + ")"));
            }
        }
        return out;
    }
}
