#pragma once

#include "storage/file_types.hpp"
#include <array>
#include <atomic>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace computer_center::storage
{
    inline constexpr std::size_t kLargestFilesLimit = 200;

    struct DirectoryNode
    {
        std::string name;
        std::uint32_t parent = 0; // the root is its own parent
        std::uint64_t ownBytes = 0; // the directory itself and files directly inside
        std::uint64_t totalBytes = 0; // including all subdirectories
        std::uint64_t files = 0; // files directly inside
        std::uint64_t totalFiles = 0;
        std::vector<std::uint32_t> children; // largest first
    };

    struct LargeFile
    {
        std::string path;
        std::uint64_t bytes = 0; // allocated on disk
        std::uint64_t apparentBytes = 0;
        std::int64_t modified = 0;
    };

    struct ExtensionUsage
    {
        std::string extension; // empty = without extension
        FileCategory category = FileCategory::Other;
        std::uint64_t bytes = 0;
        std::uint64_t files = 0;
    };

    struct ScanResult
    {
        std::string root;
        std::vector<DirectoryNode> directories; // [0] is the root
        std::vector<LargeFile> largest; // largest first
        std::vector<ExtensionUsage> extensions; // largest first
        std::array<std::uint64_t, kFileCategoryCount> categoryBytes{};
        std::array<std::uint64_t, kFileCategoryCount> categoryFiles{};
        std::uint64_t inaccessible = 0; // directories that could not be read
        std::uint64_t skippedMounts = 0; // other file systems below the root
        std::uint64_t hardLinkDuplicates = 0;
        double seconds = 0.0;
        bool cancelled = false;
        std::string error; // the root itself could not be read
        // how full the file system is, for comparison with the sum
        std::uint64_t filesystemTotal = 0;
        std::uint64_t filesystemUsed = 0;
        std::string filesystemType;

        [[nodiscard]] std::string pathOf(std::uint32_t directory) const;
        [[nodiscard]] std::uint64_t totalBytes() const { return directories.empty() ? 0 : directories.front().totalBytes; }
    };

    struct ScanProgress
    {
        std::uint64_t files = 0;
        std::uint64_t directories = 0;
        std::uint64_t bytes = 0;
        std::uint64_t inaccessible = 0;
        double seconds = 0.0;
        std::string current;
    };

    /**
      allocated space (st_blocks) below a folder, like du -x
       not followed: symbolic links, other mounted file systems
       counted once: hard links
     */
    class Scanner
    {
        public:
            explicit Scanner(std::function<void()> onFinished = {});
            ~Scanner();
            Scanner(const Scanner&) = delete;
            Scanner& operator=(const Scanner&) = delete;
            // starts in the background; a running scan is cancelled first
            void start(const std::string& root);
            void cancel();
            [[nodiscard]] bool running() const { return m_running.load(); }
            [[nodiscard]] ScanProgress progress() const;
            // the last finished scan, null before the first one
            [[nodiscard]] std::shared_ptr<const ScanResult> result() const;
            // synchronous variant used by the background thread and the tests
            [[nodiscard]] ScanResult scan(const std::string& root);

        private:
            std::function<void()> m_onFinished;
            std::thread m_thread;
            std::atomic<bool> m_running{false};
            std::atomic<bool> m_cancel{false};
            std::atomic<std::uint64_t> m_files{0};
            std::atomic<std::uint64_t> m_directories{0};
            std::atomic<std::uint64_t> m_bytes{0};
            std::atomic<std::uint64_t> m_inaccessible{0};
            mutable std::mutex m_mutex;
            std::string m_current;
            std::int64_t m_startedNs = 0;
            std::shared_ptr<const ScanResult> m_result;
    };
}
