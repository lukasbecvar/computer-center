#pragma once
#include <cstddef>
#include <fstream>
#include <mutex>
#include <string>

namespace computer_center
{
    enum class LogLevel
    {
        Debug = 0,
        Info = 1,
        Warning = 2,
        Error = 3
    };

    class Logger
    {
        public:
            static Logger& instance();
            void init(const std::string& directory, LogLevel level = LogLevel::Info, size_t maxBytes = 1024 * 1024, int maxFiles = 3);
            void setLevel(LogLevel level);
            LogLevel level() const;
            void log(LogLevel level, const std::string& message);
            void debug(const std::string& m);
            void info(const std::string& m);
            void warn(const std::string& m);
            void error(const std::string& m);
            void flush();
            std::string filePath() const;
            static LogLevel parseLevel(const std::string& s);
            static const char* levelName(LogLevel l);

        private:
            Logger() = default;
            void rotateIfNeeded();
            void openLocked();
            std::string makeRotatedName(int index) const;
            mutable std::mutex m_mu;
            std::ofstream m_out;
            std::string m_dir;
            std::string m_path;
            LogLevel m_level = LogLevel::Info;
            size_t m_maxBytes = 1024 * 1024;
            int m_maxFiles = 3;
            bool m_initialized = false;
    };
}

namespace computer_center::utils
{
    inline void logDebug(const std::string& message)
    {
        Logger::instance().debug(message);
    }

    inline void logInfo(const std::string& message)
    {
        Logger::instance().info(message);
    }

    inline void logWarn(const std::string& message)
    {
        Logger::instance().warn(message);
    }

    inline void logError(const std::string& message)
    {
        Logger::instance().error(message);
    }
}
