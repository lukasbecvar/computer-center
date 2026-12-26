#pragma once

#include <chrono>
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace computer_center
{
    // one measured value of a moment; the key stays the same when the name changes
    struct RecordedValue
    {
        std::string key;
        std::string name;
        std::string unit;
        int decimals = 1;
        std::optional<double> value; // empty when it cannot be read right now
    };

    // CSV with one row per moment; every row reaches the disk, so that the last ones survive a crash of the computer
    class RecordingFile
    {
        public:
            RecordingFile() = default;
            ~RecordingFile();
            RecordingFile(const RecordingFile&) = delete;
            RecordingFile& operator=(const RecordingFile&) = delete;
            // creates a new file named after the time
            [[nodiscard]] bool open(const std::string& directory, std::chrono::system_clock::time_point now, std::string& error);
            // values with a new key get a new column at the end
            [[nodiscard]] bool append(std::chrono::system_clock::time_point now, const std::vector<RecordedValue>& values, std::string& error);
            void close();
            [[nodiscard]] bool isOpen() const { return m_file >= 0; }
            [[nodiscard]] const std::string& path() const { return m_path; }
            [[nodiscard]] std::uint64_t bytes() const { return m_bytes; }

        private:
            [[nodiscard]] bool writeText(const std::string& text, std::string& error);
            [[nodiscard]] bool addColumns(const std::vector<RecordedValue>& values, std::string& error);
            int m_file = -1;
            std::string m_path;
            std::uint64_t m_bytes = 0;
            std::map<std::string, std::size_t> m_columns; // by key
            std::vector<std::string> m_titles;
            std::chrono::steady_clock::time_point m_synced{};
    };

    struct RecordingInfo
    {
        std::string path;
        std::string started; // YYYY-MM-DD HH:MM:SS
        std::string ended;
        double seconds = 0.0; // between the first and the last row
        std::uint64_t bytes = 0;
    };

    // newest first
    [[nodiscard]] std::vector<RecordingInfo> listRecordings(const std::string& directory);
    // copies a recording, also one that is still being written
    [[nodiscard]] bool exportRecording(const std::string& source, const std::string& target, std::string& error);
    // only files created by RecordingFile are ever deleted
    [[nodiscard]] bool removeRecording(const std::string& path, std::string& error);
}
