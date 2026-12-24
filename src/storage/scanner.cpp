#include "storage/scanner.hpp"
#include "storage/block_devices.hpp"
#include "utils/logger.hpp"
#include <algorithm>
#include <cerrno>
#include <chrono>
#include <cstring>
#include <queue>
#include <unordered_map>
#include <unordered_set>
#include <dirent.h>
#include <fcntl.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <sys/syscall.h>
#include <sys/sysmacros.h>
#include <unistd.h>

namespace computer_center::storage
{
    namespace
    {
        constexpr std::uint64_t kBlock = 512;

        struct FileId
        {
            std::uint64_t device;
            std::uint64_t inode;
            bool operator==(const FileId&) const = default;
        };

        struct FileIdHash
        {
            std::size_t operator()(const FileId& id) const noexcept
            {
                return std::hash<std::uint64_t>{}(id.inode * 0x9E3779B97F4A7C15ULL ^ id.device);
            }
        };

        struct Usage
        {
            std::uint64_t bytes = 0;
            std::uint64_t files = 0;
        };

        // disk analysis must not slow down whatever else the user is doing
        void lowerPriority()
        {
            constexpr int kIoprioWhoProcess = 1;
            constexpr int kIoprioClassIdle = 3;
            ::syscall(SYS_ioprio_set, kIoprioWhoProcess, 0, kIoprioClassIdle << 13);
            (void)::setpriority(PRIO_PROCESS, static_cast<id_t>(::syscall(SYS_gettid)), 15);
        }

        std::uint64_t deviceOf(const struct statx& info)
        {
            return makedev(info.stx_dev_major, info.stx_dev_minor);
        }

        std::int64_t nowNs()
        {
            return std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
        }

        std::string joinPath(const std::string& directory, const std::string& name)
        {
            return directory.ends_with('/') ? directory + name : directory + "/" + name;
        }
    }

    std::string ScanResult::pathOf(std::uint32_t directory) const
    {
        std::vector<const std::string*> parts;
        while (directory != 0 && directory < directories.size())
        {
            parts.push_back(&directories[directory].name);
            directory = directories[directory].parent;
        }
        std::string path = root;
        for (auto it = parts.rbegin(); it != parts.rend(); ++it)
        {
            path = joinPath(path, **it);
        }
        return path;
    }

    Scanner::Scanner(std::function<void()> onFinished): m_onFinished(std::move(onFinished)) {}

    Scanner::~Scanner()
    {
        cancel();
        if (m_thread.joinable())
        {
            m_thread.join();
        }
    }

    void Scanner::cancel()
    {
        m_cancel = true;
    }

    void Scanner::start(const std::string& root)
    {
        cancel();
        if (m_thread.joinable())
        {
            m_thread.join();
        }
        m_cancel = false;
        m_running = true;
        {
            const std::lock_guard<std::mutex> lock(m_mutex);
            m_current = root;
            m_startedNs = nowNs();
        }
        m_thread = std::thread([this, root]
        {
            lowerPriority();
            auto result = std::make_shared<ScanResult>();
            try
            {
                *result = scan(root);
            }
            catch (const std::exception& error)
            {
                *result = ScanResult{};
                result->root = root;
                result->error = error.what();
                utils::logError(std::string("disk scan: ") + error.what());
            }
            {
                const std::lock_guard<std::mutex> lock(m_mutex);
                m_result = std::move(result);
            }
            m_running = false;
            if (m_onFinished)
            {
                m_onFinished();
            }
        });
    }

    ScanProgress Scanner::progress() const
    {
        ScanProgress progress;
        progress.files = m_files.load();
        progress.directories = m_directories.load();
        progress.bytes = m_bytes.load();
        progress.inaccessible = m_inaccessible.load();
        const std::lock_guard<std::mutex> lock(m_mutex);
        progress.current = m_current;
        progress.seconds = static_cast<double>(nowNs() - m_startedNs) / 1e9;
        return progress;
    }

    std::shared_ptr<const ScanResult> Scanner::result() const
    {
        const std::lock_guard<std::mutex> lock(m_mutex);
        return m_result;
    }

    ScanResult Scanner::scan(const std::string& root)
    {
        const auto started = std::chrono::steady_clock::now();
        m_files = 0;
        m_directories = 0;
        m_bytes = 0;
        m_inaccessible = 0;

        ScanResult result;
        result.root = root.size() > 1 && root.ends_with('/') ? root.substr(0, root.find_last_not_of('/') + 1) : root;
        if (result.root.empty())
        {
            result.root = "/";
        }

        constexpr unsigned kMask = STATX_TYPE | STATX_NLINK | STATX_INO | STATX_SIZE | STATX_BLOCKS | STATX_MTIME;
        struct statx rootInfo {};
        // the root may be a symbolic link, everything below may not
        if (::statx(AT_FDCWD, result.root.c_str(), 0, kMask, &rootInfo) != 0)
        {
            result.error = std::strerror(errno);
            return result;
        }
        if (!S_ISDIR(rootInfo.stx_mode))
        {
            result.error = "Not a folder";
            return result;
        }
        const std::uint64_t device = deviceOf(rootInfo);

        if (struct statvfs info {}; ::statvfs(result.root.c_str(), &info) == 0)
        {
            const std::uint64_t fragment = info.f_frsize > 0 ? info.f_frsize : info.f_bsize;
            result.filesystemTotal = info.f_blocks * fragment;
            result.filesystemUsed = (info.f_blocks - info.f_bfree) * fragment;
        }
        result.filesystemType = filesystemTypeOf(result.root);

        std::unordered_set<FileId, FileIdHash> links;
        std::unordered_map<std::string, Usage> extensions;
        const auto smaller = [](const LargeFile& a, const LargeFile& b) { return a.bytes > b.bytes; };
        std::priority_queue<LargeFile, std::vector<LargeFile>, decltype(smaller)> largest(smaller);

        DirectoryNode rootNode;
        rootNode.name = result.root;
        rootNode.ownBytes = rootInfo.stx_blocks * kBlock;
        result.directories.push_back(std::move(rootNode));
        m_bytes += rootInfo.stx_blocks * kBlock;

        std::vector<std::uint32_t> pending{0};
        while (!pending.empty() && !m_cancel.load())
        {
            const std::uint32_t index = pending.back();
            pending.pop_back();
            const std::string path = result.pathOf(index);
            {
                const std::lock_guard<std::mutex> lock(m_mutex);
                m_current = path;
            }
            ++m_directories;
            const int fd = ::open(path.c_str(), O_RDONLY | O_DIRECTORY | O_CLOEXEC | (index == 0 ? 0 : O_NOFOLLOW));
            DIR* directory = fd >= 0 ? ::fdopendir(fd) : nullptr;
            if (directory == nullptr)
            {
                if (index == 0)
                {
                    result.error = std::strerror(errno);
                }
                if (fd >= 0)
                {
                    ::close(fd);
                }
                ++result.inaccessible;
                ++m_inaccessible;
                continue;
            }
            while (!m_cancel.load())
            {
                errno = 0;
                const struct dirent* entry = ::readdir(directory);
                if (entry == nullptr)
                {
                    if (errno != 0)
                    {
                        ++result.inaccessible;
                        ++m_inaccessible;
                    }
                    break;
                }
                const std::string_view name = entry->d_name;
                if (name == "." || name == "..")
                {
                    continue;
                }
                struct statx info {};
                if (::statx(fd, entry->d_name, AT_SYMLINK_NOFOLLOW | AT_NO_AUTOMOUNT, kMask, &info) != 0)
                {
                    if (errno != ENOENT) // deleted meanwhile
                    {
                        ++result.inaccessible;
                        ++m_inaccessible;
                    }
                    continue;
                }
                const std::uint64_t bytes = info.stx_blocks * kBlock;
                if (S_ISDIR(info.stx_mode))
                {
                    // the attribute also catches bind mounts of the same file system
                    if (deviceOf(info) != device || (info.stx_attributes & STATX_ATTR_MOUNT_ROOT) != 0)
                    {
                        ++result.skippedMounts;
                        continue;
                    }
                    const auto child = static_cast<std::uint32_t>(result.directories.size());
                    DirectoryNode node;
                    node.name = std::string(name);
                    node.parent = index;
                    node.ownBytes = bytes;
                    result.directories.push_back(std::move(node));
                    result.directories[index].children.push_back(child);
                    pending.push_back(child);
                    m_bytes += bytes;
                    continue;
                }
                if (info.stx_nlink > 1 && !links.insert(FileId{deviceOf(info), info.stx_ino}).second)
                {
                    ++result.hardLinkDuplicates;
                    continue;
                }
                auto& node = result.directories[index];
                node.ownBytes += bytes;
                ++node.files;
                m_bytes += bytes;
                ++m_files;
                if (!S_ISREG(info.stx_mode))
                {
                    continue;
                }
                auto& usage = extensions[fileExtension(name)];
                usage.bytes += bytes;
                ++usage.files;
                if (bytes > 0 && (largest.size() < kLargestFilesLimit || bytes > largest.top().bytes))
                {
                    if (largest.size() == kLargestFilesLimit)
                    {
                        largest.pop();
                    }
                    largest.push(LargeFile{joinPath(path, std::string(name)), bytes, info.stx_size, info.stx_mtime.tv_sec});
                }
            }
            ::closedir(directory);
        }
        result.cancelled = m_cancel.load();

        // children always follow their parent, so one backward pass sums everything up
        for (std::size_t i = result.directories.size(); i-- > 0;)
        {
            auto& node = result.directories[i];
            node.totalBytes += node.ownBytes;
            node.totalFiles += node.files;
            if (i > 0)
            {
                result.directories[node.parent].totalBytes += node.totalBytes;
                result.directories[node.parent].totalFiles += node.totalFiles;
            }
        }
        for (auto& node : result.directories)
        {
            std::sort(node.children.begin(), node.children.end(), [&result](std::uint32_t a, std::uint32_t b) { return result.directories[a].totalBytes > result.directories[b].totalBytes; });
        }
        while (!largest.empty())
        {
            result.largest.push_back(largest.top());
            largest.pop();
        }
        std::reverse(result.largest.begin(), result.largest.end());
        for (const auto& [extension, usage] : extensions)
        {
            const auto category = categoryForExtension(extension);
            result.extensions.push_back(ExtensionUsage{extension, category, usage.bytes, usage.files});
            result.categoryBytes[static_cast<std::size_t>(category)] += usage.bytes;
            result.categoryFiles[static_cast<std::size_t>(category)] += usage.files;
        }
        std::sort(result.extensions.begin(), result.extensions.end(), [](const ExtensionUsage& a, const ExtensionUsage& b) { return a.bytes != b.bytes ? a.bytes > b.bytes : a.extension < b.extension; });
        result.seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - started).count();
        return result;
    }
}
