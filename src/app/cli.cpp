#include "app/cli.hpp"
#include "utils/parse.hpp"

namespace computer_center
{
    CliOptions parseCli(const std::vector<std::string>& arguments)
    {
        CliOptions options;
        for (std::size_t i = 0; i < arguments.size(); ++i)
        {
            const std::string& argument = arguments[i];
            const auto value = [&](std::string& target)
            {
                if (i + 1 >= arguments.size())
                {
                    options.error = "Option " + argument + " needs a value";
                    return false;
                }
                target = arguments[++i];
                return true;
            };
            std::string text;
            if (argument == "--help" || argument == "-h")
            {
                options.help = true;
            }
            else if (argument == "--version" || argument == "-V")
            {
                options.version = true;
            }
            else if (argument == "--minimized")
            {
                options.minimized = true;
            }
            else if (argument == "--page")
            {
                (void)value(options.page);
            }
            else if (argument == "--screenshot")
            {
                (void)value(options.screenshot);
            }
            else if (argument == "--size")
            {
                if (value(text))
                {
                    const auto separator = text.find('x');
                    std::uint64_t width = 0;
                    std::uint64_t height = 0;
                    if (separator == std::string::npos || !utils::parseU64(text.substr(0, separator), width) || !utils::parseU64(text.substr(separator + 1), height) || width < 200 || height < 200 || width > 8192 || height > 8192)
                    {
                        options.error = "Invalid size: " + text;
                    }
                    else
                    {
                        options.width = static_cast<int>(width);
                        options.height = static_cast<int>(height);
                    }
                }
            }
            else if (argument == "--delay")
            {
                std::uint64_t delay = 0;
                if (value(text))
                {
                    if (!utils::parseU64(text, delay) || delay > 600000)
                    {
                        options.error = "Invalid delay: " + text;
                    }
                    else
                    {
                        options.delayMs = static_cast<int>(delay);
                    }
                }
            }
            else
            {
                options.error = "Unknown option: " + argument;
            }
            if (!options.error.empty())
            {
                break;
            }
        }
        return options;
    }

    std::string cliHelp()
    {
        return "Computer Center - system overview, sensors and disk analysis\n\n"
               "Usage: computer-center [options]\n"
               "  --page NAME         open a page: dashboard, cpu, memory, gpu, disks, network, temperatures, logging, hardware, system, journal\n"
               "  --minimized         start hidden in the tray\n"
               "  --screenshot FILE   save a picture of the window (BMP) and quit\n"
               "  --size WxH          window size\n"
               "  --delay MS          time before the screenshot is taken\n"
               "  --version           show the version\n"
               "  --help              show this help\n";
    }
}
