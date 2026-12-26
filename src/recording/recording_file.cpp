#include "recording/recording_file.hpp"
#include "utils/fs.hpp"
#include "utils/parse.hpp"
#include <algorithm>
#include <cerrno>
#include <charconv>
#include <cstring>
#include <ctime>
#include <fcntl.h>
#include <filesystem>
#include <fstream>
#include <set>
#include <unistd.h>

namespace computer_center
{
    namespace fs = std::filesystem;

    namespace
    {
        constexpr std::string_view kPrefix = "computer-center_";
        constexpr std::size_t kTimeLength = 19; // YYYY-MM-DD HH:MM:SS

        std::string localTime(std::chrono::system_clock::time_point time)
        {
            const std::time_t seconds = std::chrono::system_clock::to_time_t(time);
            std::tm parts{};
            ::localtime_r(&seconds, &parts);
            char text[32];
            return std::string(text, std::strftime(text, sizeof(text), "%Y-%m-%d %H:%M:%S", &parts));
        }

        std::optional<std::time_t> parseTime(const std::string& text)
        {
            std::tm parts{};
            const char* end = ::strptime(text.c_str(), "%Y-%m-%d %H:%M:%S", &parts);
            if (end == nullptr || *end != '\0')
            {
                return std::nullopt;
            }
            parts.tm_isdst = -1;
            return std::mktime(&parts);
        }

        std::string quoted(const std::string& text)
        {
            if (text.find_first_of(",\"\r\n") == std::string::npos)
            {
                return text;
            }
            std::string result = "\"";
            for (const char c : text)
            {
                result += c == '"' ? "\"\"" : std::string(1, c);
            }
            return result + "\"";
        }

        // always with a decimal point, whatever the language of the system is
        std::string number(double value, int decimals)
        {
            char text[64];
            const auto result = std::to_chars(text, text + sizeof(text), value, std::chars_format::fixed, decimals);
            return result.ec == std::errc{} ? std::string(text, result.ptr) : std::string();
        }

        std::string systemError(const std::string& what)
        {
            return what + ": " + std::strerror(errno);
        }

        bool isRecording(const fs::path& path)
        {
            const std::string name = path.filename().string();
            return name.starts_with(kPrefix) && name.ends_with(".csv");
        }

        // time at the start of the first and the last complete row
        void readTimes(RecordingInfo& info)
        {
            std::ifstream file(info.path, std::ios::binary);
            std::string line;
            if (!std::getline(file, line) || !std::getline(file, line))
            {
                return;
            }
            info.started = line.substr(0, kTimeLength);
            info.ended = info.started;
            constexpr std::uint64_t kTail = 64U * 1024U;
            file.clear();
            file.seekg(static_cast<std::streamoff>(info.bytes > kTail ? info.bytes - kTail : 0));
            std::string tail(static_cast<std::size_t>(std::min(info.bytes, kTail)), '\0');
            file.read(tail.data(), static_cast<std::streamsize>(tail.size()));
            tail.resize(static_cast<std::size_t>(std::max<std::streamsize>(0, file.gcount())));
            const auto end = tail.rfind('\n');
            const auto start = end == std::string::npos || end == 0 ? std::string::npos : tail.rfind('\n', end - 1);
            if (start != std::string::npos)
            {
                info.ended = tail.substr(start + 1, kTimeLength);
            }
            const auto from = parseTime(info.started);
            const auto to = parseTime(info.ended);
            if (from.has_value() && to.has_value())
            {
                info.seconds = std::max(0.0, std::difftime(*to, *from));
            }
        }
    }

    RecordingFile::~RecordingFile()
    {
        close();
    }

    void RecordingFile::close()
    {
        if (m_file >= 0)
        {
            ::fdatasync(m_file);
            ::close(m_file);
            m_file = -1;
        }
    }

    bool RecordingFile::open(const std::string& directory, std::chrono::system_clock::time_point now, std::string& error)
    {
        close();
        if (!utils::ensureDirectory(directory, error))
        {
            return false;
        }
        std::string stamp = localTime(now);
        std::replace(stamp.begin(), stamp.end(), ' ', '_');
        std::replace(stamp.begin(), stamp.end(), ':', '-');
        const std::string base = directory + "/" + std::string(kPrefix) + stamp;
        for (int i = 1; i < 100 && m_file < 0; ++i)
        {
            m_path = base + (i == 1 ? "" : "-" + std::to_string(i)) + ".csv";
            m_file = ::open(m_path.c_str(), O_WRONLY | O_CREAT | O_EXCL | O_APPEND | O_CLOEXEC, 0644);
            if (m_file < 0 && errno != EEXIST)
            {
                break;
            }
        }
        if (m_file < 0)
        {
            error = systemError("Cannot create the log");
            return false;
        }
        m_bytes = 0;
        m_columns.clear();
        m_titles = {"Time"};
        m_synced = {};
        return true;
    }

    bool RecordingFile::writeText(const std::string& text, std::string& error)
    {
        std::size_t done = 0;
        while (done < text.size())
        {
            const auto written = ::write(m_file, text.data() + done, text.size() - done);
            if (written < 0 && errno == EINTR)
            {
                continue;
            }
            if (written <= 0)
            {
                error = systemError("Cannot write the log");
                return false;
            }
            done += static_cast<std::size_t>(written);
        }
        m_bytes += text.size();
        return true;
    }

    bool RecordingFile::addColumns(const std::vector<RecordedValue>& values, std::string& error)
    {
        const std::size_t before = m_titles.size();
        std::set<std::string> used(m_titles.begin(), m_titles.end());
        for (const auto& item : values)
        {
            if (m_columns.contains(item.key))
            {
                continue;
            }
            const std::string unit = item.unit.empty() ? "" : " [" + item.unit + "]";
            std::string title = item.name + unit;
            for (int i = 2; !used.insert(title).second; ++i)
            {
                title = item.name + " (" + std::to_string(i) + ")" + unit;
            }
            m_columns[item.key] = m_titles.size();
            m_titles.push_back(title);
        }
        if (m_titles.size() == before)
        {
            return true;
        }
        std::string header;
        for (const auto& title : m_titles)
        {
            header += (header.empty() ? "" : ",") + quoted(title);
        }
        header += "\n";
        if (m_bytes == 0)
        {
            return writeText(header, error);
        }

        // a device was connected later: write the file again with the longer header and filled up rows
        const std::string temporary = m_path + ".tmp";
        const std::string padding(m_titles.size() - before, ',');
        {
            std::ifstream old(m_path, std::ios::binary);
            std::ofstream fresh(temporary, std::ios::binary | std::ios::trunc);
            fresh << header;
            std::string line;
            std::getline(old, line);
            while (std::getline(old, line))
            {
                fresh << line << padding << '\n';
            }
            fresh.close();
            if (old.bad() || !fresh)
            {
                error = "Cannot add a column to the log";
                std::remove(temporary.c_str());
                return false;
            }
        }
        const int file = ::open(temporary.c_str(), O_WRONLY | O_APPEND | O_CLOEXEC);
        if (file < 0 || ::fdatasync(file) != 0 || ::rename(temporary.c_str(), m_path.c_str()) != 0)
        {
            error = systemError("Cannot add a column to the log");
            if (file >= 0)
            {
                ::close(file);
            }
            std::remove(temporary.c_str());
            return false;
        }
        ::close(m_file);
        m_file = file;
        std::error_code ignored;
        m_bytes = static_cast<std::uint64_t>(fs::file_size(m_path, ignored));
        return true;
    }

    bool RecordingFile::append(std::chrono::system_clock::time_point now, const std::vector<RecordedValue>& values, std::string& error)
    {
        if (!isOpen())
        {
            error = "The log is not open";
            return false;
        }
        if (!addColumns(values, error))
        {
            return false;
        }
        std::vector<std::string> cells(m_titles.size());
        cells[0] = localTime(now);
        for (const auto& item : values)
        {
            if (item.value.has_value())
            {
                cells[m_columns[item.key]] = number(*item.value, item.decimals);
            }
        }
        std::string row;
        for (std::size_t i = 0; i < cells.size(); ++i)
        {
            row += (i == 0 ? "" : ",") + cells[i];
        }
        if (!writeText(row + "\n", error))
        {
            return false;
        }
        // the last seconds before a crash matter most, but do not wear the disk every second
        const auto time = std::chrono::steady_clock::now();
        if (m_synced == std::chrono::steady_clock::time_point{} || time - m_synced >= std::chrono::milliseconds(4500))
        {
            ::fdatasync(m_file);
            m_synced = time;
        }
        return true;
    }

    std::vector<RecordingInfo> listRecordings(const std::string& directory)
    {
        std::vector<RecordingInfo> result;
        std::error_code error;
        for (fs::directory_iterator it(directory, error), end; !error && it != end; it.increment(error))
        {
            std::error_code ignored;
            if (!isRecording(it->path()) || !it->is_regular_file(ignored))
            {
                continue;
            }
            RecordingInfo info;
            info.path = it->path().string();
            info.bytes = static_cast<std::uint64_t>(it->file_size(ignored));
            readTimes(info);
            result.push_back(std::move(info));
        }
        // the names contain the time
        std::sort(result.begin(), result.end(), [](const auto& a, const auto& b) { return a.path > b.path; });
        return result;
    }

    bool exportRecording(const std::string& source, const std::string& target, std::string& error)
    {
        std::error_code code;
        if (fs::equivalent(source, target, code))
        {
            error = "This is the log itself, choose another place";
            return false;
        }
        code.clear();
        fs::copy_file(source, target, fs::copy_options::overwrite_existing, code);
        if (code)
        {
            error = "Cannot export the log: " + code.message();
            return false;
        }
        return true;
    }

    bool removeRecording(const std::string& path, std::string& error)
    {
        std::error_code code;
        if (!isRecording(path) || !fs::is_regular_file(fs::symlink_status(path, code)))
        {
            error = "This is not a log";
            return false;
        }
        if (!fs::remove(path, code))
        {
            error = "Cannot delete the log: " + code.message();
            return false;
        }
        return true;
    }
}
