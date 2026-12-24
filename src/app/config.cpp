#include "app/config.hpp"
#include "sensors/sensor_manager.hpp"
#include "utils/fs.hpp"
#include "utils/logger.hpp"
#include "utils/parse.hpp"
#include <algorithm>
#include <charconv>
#include <cmath>
#include <sstream>
#include <string_view>

namespace computer_center
{
    namespace
    {
        // cuts a trailing comment, ignoring # inside strings
        std::string_view stripComment(std::string_view line)
        {
            bool quoted = false;
            for (std::size_t i = 0; i < line.size(); ++i)
            {
                if (quoted && line[i] == '\\')
                {
                    ++i;
                }
                else if (line[i] == '"')
                {
                    quoted = !quoted;
                }
                else if (line[i] == '#' && !quoted)
                {
                    return line.substr(0, i);
                }
            }
            return line;
        }

        std::string unquote(std::string_view text)
        {
            text = utils::trim(text);
            if (text.size() < 2 || text.front() != '"' || text.back() != '"')
            {
                return std::string(text);
            }
            text = text.substr(1, text.size() - 2);
            std::string result;
            result.reserve(text.size());
            for (std::size_t i = 0; i < text.size(); ++i)
            {
                if (text[i] == '\\' && i + 1 < text.size())
                {
                    ++i;
                    result.push_back(text[i] == 'n' ? '\n' : text[i]);
                }
                else
                {
                    result.push_back(text[i]);
                }
            }
            return result;
        }

        std::string quote(std::string_view text)
        {
            std::string result = "\"";
            for (const char c : text)
            {
                if (c == '\\' || c == '"')
                {
                    result.push_back('\\');
                    result.push_back(c);
                }
                else if (c == '\n')
                {
                    result += "\\n";
                }
                else
                {
                    result.push_back(c);
                }
            }
            return result + "\"";
        }

        void readBool(std::string_view text, bool& target)
        {
            if (text == "true")
            {
                target = true;
            }
            else if (text == "false")
            {
                target = false;
            }
        }

        void readInt(std::string_view text, int& target, int low, int high)
        {
            int value = 0;
            const auto result = std::from_chars(text.data(), text.data() + text.size(), value);
            if (result.ec == std::errc{} && result.ptr == text.data() + text.size())
            {
                target = std::clamp(value, low, high);
            }
        }

        const char* boolText(bool value)
        {
            return value ? "true" : "false";
        }

        void applyApp(AppConfig& config, std::string_view key, std::string_view value)
        {
            if (key == "refresh_interval_ms")
            {
                readInt(value, config.refreshIntervalMs, 250, 60000);
            }
            else if (key == "sensor_interval_ms")
            {
                readInt(value, config.sensorIntervalMs, 250, 60000);
            }
            else if (key == "start_minimized")
            {
                readBool(value, config.startMinimized);
            }
            else if (key == "start_with_system")
            {
                readBool(value, config.startWithSystem);
            }
            else if (key == "show_tray")
            {
                readBool(value, config.showTray);
            }
            else if (key == "close_to_tray")
            {
                readBool(value, config.closeToTray);
            }
            else if (key == "enable_notifications")
            {
                readBool(value, config.enableNotifications);
            }
            else if (key == "log_level")
            {
                config.logLevel = unquote(value);
            }
            else if (key == "log_max_bytes")
            {
                readInt(value, config.logMaxBytes, 1024, 100 * 1024 * 1024);
            }
            else if (key == "log_max_files")
            {
                readInt(value, config.logMaxFiles, 1, 20);
            }
            else if (key == "alarm_cooldown_seconds")
            {
                readInt(value, config.alarmCooldownSeconds, 0, 86400);
            }
            else if (key == "window_width")
            {
                readInt(value, config.windowWidth, 200, 16384);
            }
            else if (key == "window_height")
            {
                readInt(value, config.windowHeight, 200, 16384);
            }
            else if (key == "scan_path")
            {
                config.scanPath = unquote(value);
            }
            else if (key == "history_minutes")
            {
                int minutes = config.historyMinutes;
                readInt(value, minutes, 0, 720);
                constexpr int allowed[] = {0, 5, 15, 30, 60, 180, 720};
                if (std::find(std::begin(allowed), std::end(allowed), minutes) != std::end(allowed))
                {
                    config.historyMinutes = minutes;
                }
            }
            else if (key == "warning_temp_c")
            {
                double celsius = 0.0;
                if (utils::parseDouble(value, celsius) && std::isfinite(celsius))
                {
                    config.warningTempC = std::clamp(celsius, kWarningTempMinC, kWarningTempMaxC);
                }
            }
            else if (key == "hidden_pages")
            {
                config.hiddenPages.clear();
                std::istringstream stream(unquote(value));
                for (std::string page; std::getline(stream, page, ',');)
                {
                    if (const auto name = utils::trim(page); !name.empty() && name != "dashboard")
                    {
                        config.hiddenPages.emplace(name);
                    }
                }
            }
        }

        void applySensor(SensorConfig& config, std::string_view key, std::string_view value)
        {
            double celsius = 0.0;
            if (key == "visible")
            {
                readBool(value, config.visible);
            }
            else if (key == "alarm_enabled")
            {
                readBool(value, config.alarmEnabled);
            }
            else if (key == "display_name")
            {
                config.displayName = unquote(value);
            }
            else if (key == "warning" && utils::parseDouble(value, celsius))
            {
                config.warningThreshold = celsius;
            }
            else if (key == "critical" && utils::parseDouble(value, celsius))
            {
                config.criticalThreshold = celsius;
            }
        }
    }

    std::string Config::defaultPath()
    {
        return utils::xdgConfigDir() + "/config.toml";
    }

    AppConfig Config::parse(const std::string& text)
    {
        AppConfig config;
        SensorConfig* sensor = nullptr;
        bool appSection = true;
        std::string_view rest = text;
        while (!rest.empty())
        {
            const auto line = utils::trim(stripComment(utils::nextLine(rest)));
            if (line.empty())
            {
                continue;
            }
            if (line.front() == '[' && line.back() == ']')
            {
                const auto section = utils::trim(line.substr(1, line.size() - 2));
                constexpr std::string_view prefix = "sensors.";
                sensor = section.starts_with(prefix) ? &config.sensors[unquote(section.substr(prefix.size()))] : nullptr;
                appSection = section == "app";
                continue;
            }
            const auto equals = line.find('=');
            if (equals == std::string_view::npos)
            {
                continue;
            }
            const auto key = utils::trim(line.substr(0, equals));
            const auto value = utils::trim(line.substr(equals + 1));
            if (sensor != nullptr)
            {
                applySensor(*sensor, key, value);
            }
            else if (appSection)
            {
                applyApp(config, key, value);
            }
        }
        return config;
    }

    std::string Config::serialize(const AppConfig& config)
    {
        std::ostringstream out;
        out << "# Computer Center configuration\n[app]\n"
            << "refresh_interval_ms = " << config.refreshIntervalMs << "\n"
            << "sensor_interval_ms = " << config.sensorIntervalMs << "\n"
            << "history_minutes = " << config.historyMinutes << "\n"
            << "warning_temp_c = " << config.warningTempC << "\n"
            << "enable_notifications = " << boolText(config.enableNotifications) << "\n"
            << "alarm_cooldown_seconds = " << config.alarmCooldownSeconds << "\n"
            << "show_tray = " << boolText(config.showTray) << "\n"
            << "close_to_tray = " << boolText(config.closeToTray) << "\n"
            << "start_minimized = " << boolText(config.startMinimized) << "\n"
            << "start_with_system = " << boolText(config.startWithSystem) << "\n"
            << "window_width = " << config.windowWidth << "\n"
            << "window_height = " << config.windowHeight << "\n"
            << "scan_path = " << quote(config.scanPath) << "\n";
        std::string pages;
        for (const auto& page : config.hiddenPages)
        {
            pages += (pages.empty() ? "" : ",") + page;
        }
        out << "hidden_pages = " << quote(pages) << "\n"
            << "log_level = " << quote(config.logLevel) << "\n"
            << "log_max_bytes = " << config.logMaxBytes << "\n"
            << "log_max_files = " << config.logMaxFiles << "\n";
        for (const auto& [id, sensor] : config.sensors)
        {
            out << "\n[sensors." << quote(id) << "]\n"
                << "visible = " << boolText(sensor.visible) << "\n"
                << "display_name = " << quote(sensor.displayName) << "\n"
                << "alarm_enabled = " << boolText(sensor.alarmEnabled) << "\n";
            if (sensor.warningThreshold.has_value())
            {
                out << "warning = " << *sensor.warningThreshold << "\n";
            }
            if (sensor.criticalThreshold.has_value())
            {
                out << "critical = " << *sensor.criticalThreshold << "\n";
            }
        }
        return out.str();
    }

    AppConfig Config::load(const std::string& path)
    {
        const auto content = utils::readFile(path, 4U * 1024U * 1024U);
        return content.has_value() ? parse(*content) : AppConfig{};
    }

    bool Config::save(const std::string& path, const AppConfig& config)
    {
        std::string error;
        if (!utils::writeFileAtomic(path, serialize(config), error))
        {
            utils::logError("cannot save the configuration: " + error);
            return false;
        }
        return true;
    }
}
