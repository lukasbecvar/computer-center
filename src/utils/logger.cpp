#include "utils/logger.hpp"
#include <chrono>
#include <ctime>
#include <filesystem>
#include <iomanip>
#include <iostream>
#include <sstream>

namespace computer_center
{
    namespace fs = std::filesystem;

    Logger& Logger::instance()
    {
        static Logger inst;
        return inst;
    }

    void Logger::init(const std::string& directory, LogLevel level, size_t maxBytes, int maxFiles)
    {
        const std::lock_guard<std::mutex> lock(m_mu);
        m_dir = directory;
        m_level = level;
        m_maxBytes = maxBytes == 0 ? 1024 * 1024 : maxBytes;
        m_maxFiles = maxFiles < 1 ? 1 : maxFiles;
        std::error_code error;
        fs::create_directories(m_dir, error);
        if (error)
        {
            std::cerr << "cannot create the log directory " << m_dir << ": " << error.message() << "\n";
        }
        m_path = m_dir + "/computer-center.log";
        m_initialized = true;
        openLocked();
    }

    void Logger::setLevel(LogLevel level)
    {
        const std::lock_guard<std::mutex> lock(m_mu);
        m_level = level;
    }

    LogLevel Logger::level() const
    {
        const std::lock_guard<std::mutex> lock(m_mu);
        return m_level;
    }

    std::string Logger::filePath() const
    {
        const std::lock_guard<std::mutex> lock(m_mu);
        return m_path;
    }

    namespace
    {
        std::string timestampNow()
        {
            using namespace std::chrono;
            const auto now = system_clock::now();
            const auto t = system_clock::to_time_t(now);
            const auto ms = duration_cast<milliseconds>(now.time_since_epoch()) % 1000;
            std::tm tm{};
            localtime_r(&t, &tm);
            std::ostringstream oss;
            oss << std::put_time(&tm, "%Y-%m-%d %H:%M:%S") << '.' << std::setfill('0') << std::setw(3) << ms.count();
            return oss.str();
        }
    }

    const char* Logger::levelName(LogLevel l)
    {
        switch (l)
        {
            case LogLevel::Debug: return "DEBUG";
            case LogLevel::Info: return "INFO";
            case LogLevel::Warning: return "WARNING";
            case LogLevel::Error: return "ERROR";
        }
        return "INFO";
    }

    LogLevel Logger::parseLevel(const std::string& s)
    {
        std::string v = s;
        for (auto& c : v)
        {
            c = static_cast<char>(::toupper(static_cast<unsigned char>(c)));
        }
        if (v == "DEBUG")
        {
            return LogLevel::Debug;
        }
        if (v == "WARNING" || v == "WARN")
        {
            return LogLevel::Warning;
        }
        if (v == "ERROR")
        {
            return LogLevel::Error;
        }
        return LogLevel::Info;
    }

    void Logger::openLocked()
    {
        if (!m_initialized)
        {
            return;
        }
        if (m_out.is_open())
        {
            m_out.close();
        }
        m_out.open(m_path, std::ios::app);
    }

    std::string Logger::makeRotatedName(int index) const
    {
        return m_path + "." + std::to_string(index);
    }

    void Logger::rotateIfNeeded()
    {
        if (!m_initialized)
        {
            return;
        }
        std::error_code ec;
        auto sz = fs::file_size(m_path, ec);
        if (ec || sz < m_maxBytes)
        {
            return;
        }
        if (m_out.is_open())
        {
            m_out.close();
        }
        for (int i = m_maxFiles - 1; i >= 1; --i)
        {
            std::error_code e2;
            fs::remove(makeRotatedName(i + 1), e2);
            if (fs::exists(makeRotatedName(i), e2))
            {
                fs::rename(makeRotatedName(i), makeRotatedName(i + 1), e2);
            }
        }
        std::error_code e3;
        fs::rename(m_path, makeRotatedName(1), e3);
        openLocked();
    }

    void Logger::log(LogLevel level, const std::string& message)
    {
        const std::lock_guard<std::mutex> lock(m_mu);
        if (static_cast<int>(level) < static_cast<int>(m_level))
        {
            return;
        }
        if (!m_initialized)
        {
            std::cerr << "[" << levelName(level) << "] " << message << std::endl;
            return;
        }
        rotateIfNeeded();
        if (!m_out.is_open())
        {
            openLocked();
        }
        if (m_out.is_open())
        {
            m_out << timestampNow() << " [" << levelName(level) << "] " << message << '\n';
            m_out.flush();
        }
    }

    void Logger::debug(const std::string& m)
    {
        log(LogLevel::Debug, m);
    }

    void Logger::info(const std::string& m)
    {
        log(LogLevel::Info, m);
    }

    void Logger::warn(const std::string& m)
    {
        log(LogLevel::Warning, m);
    }

    void Logger::error(const std::string& m)
    {
        log(LogLevel::Error, m);
    }

    void Logger::flush()
    {
        const std::lock_guard<std::mutex> lock(m_mu);
        if (m_out.is_open())
        {
            m_out.flush();
        }
    }
}
