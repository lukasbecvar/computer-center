#include "collectors/processes.hpp"
#include "utils/format.hpp"
#include "utils/fs.hpp"
#include "utils/parse.hpp"
#include "utils/system_info.hpp"
#include <algorithm>
#include <cerrno>
#include <cstdint>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <limits>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>
#include <dirent.h>
#include <grp.h>
#include <pwd.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>

namespace computer_center::collectors
{
    namespace
    {
        constexpr std::uint64_t kPfKernelThread = 0x00200000U;
        constexpr std::uint32_t kUnknownUid = std::numeric_limits<std::uint32_t>::max();
        bool parsePidName(const char* name, std::int32_t& pid)
        {
            if (name == nullptr || name[0] == '\0')
            {
                return false;
            }
            std::uint64_t value = 0;
            if (!utils::parseU64(name, value) || value == 0 || value > static_cast<std::uint64_t>(std::numeric_limits<std::int32_t>::max()))
            {
                return false;
            }
            pid = static_cast<std::int32_t>(value);
            return true;
        }

        std::string stateToString(char state)
        {
            switch (state)
            {
                case 'R': return "running";
                case 'S': return "sleeping";
                case 'D': return "disk sleep";
                case 'Z': return "zombie";
                case 'T': return "stopped";
                case 't': return "tracing stop";
                case 'X':
                case 'x': return "dead";
                case 'I': return "idle";
                case 'W': return "paging";
                case 'P': return "parked";
                default: return "unknown";
            }
        }

        std::string userForUid(std::uint32_t uid)
        {
            if (uid == kUnknownUid)
            {
                return "?";
            }
            struct passwd entry {};
            struct passwd* result = nullptr;
            char buffer[16384];
            if (::getpwuid_r(static_cast<uid_t>(uid), &entry, buffer, sizeof(buffer), &result) == 0 && result != nullptr && result->pw_name != nullptr)
            {
                return result->pw_name;
            }
            return std::to_string(uid);
        }

        std::uint64_t readMemTotalKb()
        {
            auto content = utils::readFile("/proc/meminfo", 256U * 1024U);
            if (!content.has_value())
            {
                return 0;
            }
            std::string_view text = *content;
            while (!text.empty())
            {
                const auto line = utils::nextLine(text);
                if (!line.starts_with("MemTotal:"))
                {
                    continue;
                }
                const auto fields = utils::splitWhitespace(line.substr(9));
                std::uint64_t value = 0;
                if (!fields.empty() && utils::parseU64(fields[0], value))
                {
                    return value;
                }
            }
            return 0;
        }

        // proportional set size: shared pages are divided between the processes mapping them
        bool readPss(std::int32_t pid, std::uint64_t& pssKb)
        {
            const auto content = utils::readFile("/proc/" + std::to_string(pid) + "/smaps_rollup", 64U * 1024U);
            if (!content.has_value())
            {
                return false;
            }
            std::string_view text = *content;
            while (!text.empty())
            {
                const auto line = utils::nextLine(text);
                if (!line.starts_with("Pss:"))
                {
                    continue;
                }
                const auto fields = utils::splitWhitespace(line.substr(4));
                return !fields.empty() && utils::parseU64(fields[0], pssKb);
            }
            return false;
        }

        std::optional<std::uint32_t> readOwnerUid(std::int32_t pid)
        {
            struct stat info {};
            const std::string path = "/proc/" + std::to_string(pid);
            if (::stat(path.c_str(), &info) != 0)
            {
                return std::nullopt;
            }
            return static_cast<std::uint32_t>(info.st_uid);
        }
    }

    ProcessCollector::ProcessCollector()
    {
        m_clockTicks = ::sysconf(_SC_CLK_TCK);
        if (m_clockTicks <= 0)
        {
            m_clockTicks = 100;
        }
        m_pageSize = ::sysconf(_SC_PAGESIZE);
        if (m_pageSize <= 0)
        {
            m_pageSize = 4096;
        }
    }

    bool ProcessCollector::parseStat(std::string_view content, RawStat& out)
    {
        const auto open = content.find('(');
        const auto close = content.rfind(')');
        if (open == std::string_view::npos || close == std::string_view::npos || close <= open)
        {
            return false;
        }
        std::uint64_t pidValue = 0;
        if (!utils::parseU64(utils::trim(content.substr(0, open)), pidValue))
        {
            return false;
        }
        out.pid = static_cast<std::int32_t>(pidValue);
        out.comm = std::string(content.substr(open + 1, close - open - 1));
        const auto fields = utils::splitWhitespace(content.substr(close + 1));
        if (fields.size() < 22)
        {
            return false;
        }
        std::int64_t signedValue = 0;
        std::uint64_t unsignedValue = 0;
        if (fields[0].empty())
        {
            return false;
        }
        out.state = fields[0][0];
        if (!utils::parseI64(fields[1], signedValue))
        {
            return false;
        }
        out.ppid = static_cast<std::int32_t>(signedValue);
        if (!utils::parseU64(fields[11], unsignedValue))
        {
            return false;
        }
        out.utime = unsignedValue;
        if (!utils::parseU64(fields[12], unsignedValue))
        {
            return false;
        }
        out.stime = unsignedValue;
        if (utils::parseI64(fields[6], signedValue))
        {
            out.flags = static_cast<std::uint64_t>(signedValue);
        }
        if (!utils::parseI64(fields[15], signedValue))
        {
            return false;
        }
        out.priority = signedValue;
        if (!utils::parseI64(fields[16], signedValue))
        {
            return false;
        }
        out.nice = signedValue;
        if (!utils::parseI64(fields[17], signedValue))
        {
            return false;
        }
        out.threads = signedValue;
        if (!utils::parseU64(fields[19], unsignedValue))
        {
            return false;
        }
        out.starttime = unsignedValue;
        if (!utils::parseU64(fields[20], unsignedValue))
        {
            return false;
        }
        out.vsizeBytes = unsignedValue;
        if (!utils::parseI64(fields[21], signedValue))
        {
            return false;
        }
        out.rssPages = signedValue;
        return true;
    }

    std::string ProcessCollector::lookupUser(std::uint32_t uid)
    {
        const auto cached = m_userCache.find(uid);
        if (cached != m_userCache.end())
        {
            return cached->second;
        }
        std::string name = userForUid(uid);
        m_userCache.emplace(uid, name);
        return name;
    }

    models::ProcessInfo ProcessCollector::buildProcess(const RawStat& stat, std::uint32_t uid, bool isThread, const models::ProcessInfo* parent, std::uint64_t totalMemoryKb, double elapsedSeconds,
        const std::unordered_map<std::int32_t, Previous>& oldPrevious, std::unordered_map<std::int32_t, Previous>& nextPrevious)
    {
        models::ProcessInfo info;
        info.pid = stat.pid;
        info.ppid = stat.ppid;
        info.user = isThread && parent != nullptr ? parent->user : lookupUser(uid);
        info.state = stat.state;
        info.priority = static_cast<int>(stat.priority);
        info.nice = static_cast<int>(stat.nice);
        info.threads = stat.threads > 0 ? static_cast<unsigned int>(stat.threads) : 0;
        info.cpuTicks = stat.utime + stat.stime;
        info.startTicks = stat.starttime;
        info.kernelThread = (stat.flags & kPfKernelThread) != 0;
        info.isThread = isThread;
        info.accessible = uid != kUnknownUid;
        info.rssKb = static_cast<std::uint64_t>(std::max<std::int64_t>(0, stat.rssPages) * static_cast<std::int64_t>(m_pageSize) / 1024);
        info.virtualKb = stat.vsizeBytes / 1024;
        if (isThread && parent != nullptr)
        {
            info.rssKb = parent->rssKb;
            info.virtualKb = parent->virtualKb;
        }
        if (totalMemoryKb > 0)
        {
            info.memoryPercent = 100.0 * static_cast<double>(info.rssKb) / static_cast<double>(totalMemoryKb);
        }

        std::string command;
        if (!isThread)
        {
            if (auto raw = utils::readFile("/proc/" + std::to_string(stat.pid) + "/cmdline", 64U * 1024U); raw.has_value())
            {
                command = utils::commandLineToString(*raw);
            }
        }
        if (command.empty())
        {
            command = "[" + stat.comm + "]";
        }
        info.command = std::move(command);
        info.app = stat.comm.empty() ? "?" : stat.comm;

        if (elapsedSeconds > 0.0)
        {
            const auto previous = oldPrevious.find(stat.pid);
            if (previous != oldPrevious.end() && previous->second.starttime == stat.starttime)
            {
                info.cpuPercent = models::calculateProcessCpuPercent(previous->second.ticks, info.cpuTicks, elapsedSeconds, m_clockTicks);
            }
        }
        nextPrevious[stat.pid] = Previous{info.cpuTicks, stat.starttime};
        return info;
    }

    void ProcessCollector::addThreads(std::int32_t pid, const models::ProcessInfo& parent, std::vector<models::ProcessInfo>& out, double elapsedSeconds, bool showKernelThreads, bool havePrevious,
        const std::unordered_map<std::int32_t, Previous>& oldPrevious, std::unordered_map<std::int32_t, Previous>& nextPrevious) const
    {
        const std::string taskPath = "/proc/" + std::to_string(pid) + "/task";
        DIR* directory = ::opendir(taskPath.c_str());
        if (directory == nullptr)
        {
            return;
        }
        while (true)
        {
            errno = 0;
            struct dirent* entry = ::readdir(directory);
            if (entry == nullptr)
            {
                break;
            }
            std::int32_t tid = 0;
            if (!parsePidName(entry->d_name, tid) || tid == pid)
            {
                continue;
            }
            auto content = utils::readFile(taskPath + "/" + std::to_string(tid) + "/stat", 64U * 1024U);
            if (!content.has_value())
            {
                continue;
            }
            RawStat stat;
            if (!parseStat(*content, stat) || stat.pid != tid)
            {
                continue;
            }
            const bool kernel = (stat.flags & kPfKernelThread) != 0;
            if (kernel && !showKernelThreads)
            {
                continue;
            }

            models::ProcessInfo info;
            info.pid = tid;
            info.ppid = pid;
            info.user = parent.user;
            info.state = stat.state;
            info.priority = static_cast<int>(stat.priority);
            info.nice = static_cast<int>(stat.nice);
            info.threads = 1;
            info.cpuTicks = stat.utime + stat.stime;
            info.startTicks = stat.starttime;
            info.kernelThread = kernel;
            info.isThread = true;
            info.accessible = parent.accessible;
            info.rssKb = parent.rssKb;
            info.virtualKb = parent.virtualKb;
            info.memoryPercent = parent.memoryPercent;
            info.command = "{" + stat.comm + "}";
            info.app = stat.comm.empty() ? "?" : stat.comm;
            if (havePrevious && elapsedSeconds > 0.0)
            {
                const auto previous = oldPrevious.find(tid);
                if (previous != oldPrevious.end() && previous->second.starttime == stat.starttime)
                {
                    info.cpuPercent = models::calculateProcessCpuPercent(previous->second.ticks, info.cpuTicks, elapsedSeconds, m_clockTicks);
                }
            }
            nextPrevious[tid] = Previous{info.cpuTicks, stat.starttime};
            out.push_back(std::move(info));
        }
        ::closedir(directory);
    }

    std::shared_ptr<models::ProcessSnapshot> ProcessCollector::collect(const ProcessCollectorConfig& config)
    {
        auto snapshot = std::make_shared<models::ProcessSnapshot>();
        snapshot->clockTicks = m_clockTicks;
        snapshot->totalMemoryKb = readMemTotalKb();

        DIR* directory = ::opendir("/proc");
        if (directory == nullptr)
        {
            return snapshot;
        }

        const auto now = std::chrono::steady_clock::now();
        double elapsed = 0.0;
        if (m_hasPrevious)
        {
            elapsed = std::chrono::duration<double>(now - m_lastCollect).count();
        }
        snapshot->elapsedSeconds = elapsed > 0.0 ? elapsed : 0.0;
        const bool havePrevious = m_hasPrevious;
        auto oldPrevious = std::move(m_previous);
        m_previous.clear();
        std::unordered_map<std::int32_t, Previous> nextPrevious;
        nextPrevious.reserve(oldPrevious.size() + 64);

        int scanned = 0;
        int hidden = 0;
        while (true)
        {
            errno = 0;
            struct dirent* entry = ::readdir(directory);
            if (entry == nullptr)
            {
                break;
            }
            std::int32_t pid = 0;
            if (!parsePidName(entry->d_name, pid))
            {
                continue;
            }
            auto content = utils::readFile("/proc/" + std::to_string(pid) + "/stat", 64U * 1024U);
            if (!content.has_value())
            {
                continue;
            }
            RawStat stat;
            if (!parseStat(*content, stat) || stat.pid != pid)
            {
                continue;
            }
            ++scanned;
            const bool kernel = (stat.flags & kPfKernelThread) != 0;
            if (kernel && !config.showKernelThreads)
            {
                ++hidden;
                continue;
            }
            const auto uid = readOwnerUid(pid);
            const auto info = buildProcess(stat, uid.value_or(kUnknownUid), false, nullptr, snapshot->totalMemoryKb, elapsed, oldPrevious, nextPrevious);
            if (config.showThreads)
            {
                addThreads(pid, info, snapshot->processes, elapsed, config.showKernelThreads, havePrevious, oldPrevious, nextPrevious);
            }
            snapshot->processes.push_back(info);
        }
        ::closedir(directory);

        m_previous = std::move(nextPrevious);
        m_lastCollect = now;
        m_hasPrevious = true;
        snapshot->scanned = scanned;
        snapshot->hidden = hidden;
        snapshot->available = true;
        return snapshot;
    }

    std::shared_ptr<models::ProcessDetails> ProcessCollector::readDetails(std::int32_t pid)
    {
        auto content = utils::readFile("/proc/" + std::to_string(pid) + "/stat", 64U * 1024U);
        if (!content.has_value())
        {
            return nullptr;
        }
        RawStat stat;
        if (!parseStat(*content, stat))
        {
            return nullptr;
        }

        long clockTicks = ::sysconf(_SC_CLK_TCK);
        if (clockTicks <= 0)
        {
            clockTicks = 100;
        }
        long pageSize = ::sysconf(_SC_PAGESIZE);
        if (pageSize <= 0)
        {
            pageSize = 4096;
        }

        auto details = std::make_shared<models::ProcessDetails>();
        details->pid = stat.pid;
        details->ppid = stat.ppid;
        details->priority = static_cast<int>(stat.priority);
        details->nice = static_cast<int>(stat.nice);
        details->threads = stat.threads > 0 ? static_cast<unsigned int>(stat.threads) : 0;
        details->cpuTicks = stat.utime + stat.stime;
        details->rssKb = static_cast<std::uint64_t>(std::max<std::int64_t>(0, stat.rssPages) * static_cast<std::int64_t>(pageSize) / 1024);
        details->virtualKb = stat.vsizeBytes / 1024;
        details->startTicks = stat.starttime;
        details->kernelThread = (stat.flags & kPfKernelThread) != 0;
        details->state = stateToString(stat.state);
        if (auto uid = readOwnerUid(pid); uid.has_value())
        {
            details->user = userForUid(*uid);
        }

        if (auto raw = utils::readFile("/proc/" + std::to_string(pid) + "/cmdline", 64U * 1024U); raw.has_value())
        {
            details->command = utils::commandLineToString(*raw);
        }
        if (details->command.empty())
        {
            details->command = "[" + stat.comm + "]";
        }
        if (auto exe = utils::readSymlink("/proc/" + std::to_string(pid) + "/exe"); exe.has_value())
        {
            details->exe = *exe;
        }
        if (auto cwd = utils::readSymlink("/proc/" + std::to_string(pid) + "/cwd"); cwd.has_value())
        {
            details->cwd = *cwd;
        }

        if (auto status = utils::readFile("/proc/" + std::to_string(pid) + "/status", 256U * 1024U); status.has_value())
        {
            std::string_view text = *status;
            while (!text.empty())
            {
                const auto line = utils::nextLine(text);
                const auto colon = line.find(':');
                if (colon == std::string_view::npos)
                {
                    continue;
                }
                const auto key = utils::trim(line.substr(0, colon));
                const auto value = utils::trim(line.substr(colon + 1));
                if (key == "VmRSS")
                {
                    const auto fields = utils::splitWhitespace(value);
                    std::uint64_t parsed = 0;
                    if (!fields.empty() && utils::parseU64(fields[0], parsed))
                    {
                        details->rssKb = parsed;
                    }
                }
                else if (key == "VmSwap")
                {
                    const auto fields = utils::splitWhitespace(value);
                    std::uint64_t parsed = 0;
                    if (!fields.empty() && utils::parseU64(fields[0], parsed))
                    {
                        details->swapKb = parsed;
                    }
                }
                else if (key == "Threads")
                {
                    std::uint64_t parsed = 0;
                    if (utils::parseU64(value, parsed))
                    {
                        details->threads = static_cast<unsigned int>(parsed);
                    }
                }
            }
        }

        details->pssAvailable = readPss(pid, details->pssKb);
        details->cpuTime = utils::formatCpuTime(details->cpuTicks, clockTicks);

        const std::uint64_t bootTime = utils::readBootTimeEpoch();
        if (bootTime > 0 && clockTicks > 0)
        {
            const auto started = static_cast<std::time_t>(bootTime + static_cast<std::uint64_t>(details->startTicks) / static_cast<std::uint64_t>(clockTicks));
            std::tm local{};
            localtime_r(&started, &local);
            char buffer[64];
            std::strftime(buffer, sizeof(buffer), "%Y-%m-%d %H:%M:%S", &local);
            details->startTime = buffer;
        }

        std::error_code error;
        const std::filesystem::path fdPath = "/proc/" + std::to_string(pid) + "/fd";
        std::filesystem::directory_iterator iterator(fdPath, error);
        if (!error)
        {
            const std::filesystem::directory_iterator end;
            long count = 0;
            for (; iterator != end; iterator.increment(error))
            {
                if (error)
                {
                    count = -1;
                    break;
                }
                ++count;
            }
            details->openFds = count;
        }

        if (auto io = utils::readFile("/proc/" + std::to_string(pid) + "/io", 64U * 1024U); io.has_value())
        {
            std::string_view text = *io;
            while (!text.empty())
            {
                const auto line = utils::nextLine(text);
                const auto colon = line.find(':');
                if (colon == std::string_view::npos)
                {
                    continue;
                }
                const auto key = line.substr(0, colon);
                const auto value = utils::trim(line.substr(colon + 1));
                std::uint64_t parsed = 0;
                if (key == "read_bytes" && utils::parseU64(value, parsed))
                {
                    details->ioReadBytes = parsed;
                    details->ioAvailable = true;
                }
                else if (key == "write_bytes" && utils::parseU64(value, parsed))
                {
                    details->ioWriteBytes = parsed;
                    details->ioAvailable = true;
                }
            }
        }
        return details;
    }
}
