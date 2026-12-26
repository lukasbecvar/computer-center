#pragma once

#include "sensors/sensor.hpp"
#include <map>
#include <set>
#include <string>

namespace computer_center
{
    struct AppConfig
    {
        int refreshIntervalMs = 1000; // system metrics
        int sensorIntervalMs = 2000; // temperatures
        bool startMinimized = false;
        bool startWithSystem = false;
        bool showTray = true;
        bool closeToTray = true;
        bool enableNotifications = true;
        bool loggingEnabled = false; // recording of the values, goes on after a restart
        int loggingIntervalSeconds = 5;
        std::string logLevel = "INFO";
        int logMaxBytes = 1024 * 1024;
        int logMaxFiles = 3;
        int historyMinutes = 0; // 5/15/30/60/180/720, 0 = whole session; not saved, every start shows everything
        int alarmCooldownSeconds = 60;
        double warningTempC = 90.0; // CPU, GPU and board sensors; drives keep their own limits
        int windowWidth = 1240;
        int windowHeight = 800;
        std::string scanPath; // last scanned folder
        std::set<std::string> hiddenPages; // page ids, the dashboard cannot be hidden
        std::map<std::string, SensorConfig> sensors; // keyed by sensor id
    };

    class Config
    {
        public:
            [[nodiscard]] static std::string defaultPath();
            // missing file = defaults, malformed values fall back one by one
            [[nodiscard]] static AppConfig load(const std::string& path);
            [[nodiscard]] static bool save(const std::string& path, const AppConfig& config);
            [[nodiscard]] static AppConfig parse(const std::string& text);
            [[nodiscard]] static std::string serialize(const AppConfig& config);
    };
}
