#include "platform/process.hpp"
#include <csignal>
#include <array>
#include <cerrno>
#include <cstdlib>
#include <cstring>
#include <string_view>
#include <fcntl.h>
#include <poll.h>
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>

extern char** environ;

namespace computer_center
{
    namespace
    {
        std::vector<char*> toArgv(const std::vector<std::string>& arguments)
        {
            std::vector<char*> argv;
            for (const auto& argument : arguments)
            {
                argv.push_back(const_cast<char*>(argument.c_str()));
            }
            argv.push_back(nullptr);
            return argv;
        }

        int waitFor(pid_t pid)
        {
            int status = 0;
            while (::waitpid(pid, &status, 0) < 0)
            {
                if (errno != EINTR)
                {
                    return -1;
                }
            }
            return WIFEXITED(status) ? WEXITSTATUS(status) : (WIFSIGNALED(status) ? 128 + WTERMSIG(status) : -1);
        }
    }

    ProcessResult runProcess(const std::vector<std::string>& arguments, const std::atomic<bool>* cancel, std::size_t maxOutput)
    {
        ProcessResult result;
        std::array<int, 2> out{-1, -1};
        std::array<int, 2> err{-1, -1};
        if (arguments.empty() || ::pipe2(out.data(), O_CLOEXEC) != 0)
        {
            result.error = "cannot create a pipe";
            return result;
        }
        if (::pipe2(err.data(), O_CLOEXEC) != 0)
        {
            ::close(out[0]);
            ::close(out[1]);
            result.error = "cannot create a pipe";
            return result;
        }
        posix_spawn_file_actions_t actions;
        posix_spawn_file_actions_init(&actions);
        posix_spawn_file_actions_addopen(&actions, STDIN_FILENO, "/dev/null", O_RDONLY, 0);
        posix_spawn_file_actions_adddup2(&actions, out[1], STDOUT_FILENO);
        posix_spawn_file_actions_adddup2(&actions, err[1], STDERR_FILENO);
        pid_t pid = -1;
        auto argv = toArgv(arguments);
        const int spawned = ::posix_spawnp(&pid, argv[0], &actions, nullptr, argv.data(), environ);
        posix_spawn_file_actions_destroy(&actions);
        ::close(out[1]);
        ::close(err[1]);
        if (spawned != 0)
        {
            ::close(out[0]);
            ::close(err[0]);
            result.error = std::strerror(spawned);
            return result;
        }
        result.started = true;

        std::array<pollfd, 2> fds{pollfd{out[0], POLLIN, 0}, pollfd{err[0], POLLIN, 0}};
        std::array<std::string*, 2> targets{&result.output, &result.error};
        int openStreams = 2;
        while (openStreams > 0)
        {
            if (cancel != nullptr && cancel->load() && !result.cancelled)
            {
                result.cancelled = true;
                ::kill(pid, SIGTERM);
                break; // a setuid child cannot be signalled, do not wait for its output
            }
            const int ready = ::poll(fds.data(), fds.size(), 200);
            if (ready < 0 && errno != EINTR)
            {
                break;
            }
            for (std::size_t i = 0; ready > 0 && i < fds.size(); ++i)
            {
                if (fds[i].fd < 0 || fds[i].revents == 0)
                {
                    continue;
                }
                std::array<char, 16384> buffer{};
                const ssize_t count = ::read(fds[i].fd, buffer.data(), buffer.size());
                if (count > 0)
                {
                    if (targets[i]->size() < maxOutput)
                    {
                        targets[i]->append(buffer.data(), static_cast<std::size_t>(count));
                    }
                }
                else if (count == 0 || errno != EINTR)
                {
                    fds[i].fd = -1;
                    --openStreams;
                }
            }
        }
        ::close(out[0]);
        ::close(err[0]);
        if (result.cancelled)
        {
            // reap it if it is already gone, otherwise leave that to the exit of the application
            int status = 0;
            for (int attempt = 0; attempt < 10 && ::waitpid(pid, &status, WNOHANG) == 0; ++attempt)
            {
                ::usleep(50'000);
            }
            return result;
        }
        result.exitCode = waitFor(pid);
        return result;
    }

    bool launchDetached(const std::vector<std::string>& arguments)
    {
        const pid_t child = ::fork();
        if (child < 0)
        {
            return false;
        }
        if (child == 0)
        {
            // the grandchild is adopted by init, so no zombie is left behind
            ::setsid();
            const pid_t grandchild = ::fork();
            if (grandchild == 0)
            {
                const int null = ::open("/dev/null", O_RDWR);
                if (null >= 0)
                {
                    ::dup2(null, STDIN_FILENO);
                    ::dup2(null, STDOUT_FILENO);
                    ::dup2(null, STDERR_FILENO);
                }
                std::array<char*, 16> argv{};
                for (std::size_t i = 0; i < arguments.size() && i + 1 < argv.size(); ++i)
                {
                    argv[i] = const_cast<char*>(arguments[i].c_str());
                }
                ::execvp(argv[0], argv.data());
                ::_exit(127);
            }
            ::_exit(grandchild < 0 ? 1 : 0);
        }
        return waitFor(child) == 0;
    }

    std::string findProgram(const std::string& name)
    {
        const char* path = std::getenv("PATH");
        const std::string directories = std::string(path != nullptr ? path : "/usr/bin:/bin") + ":/usr/sbin:/sbin:/usr/local/sbin";
        std::string_view rest = directories;
        while (!rest.empty())
        {
            const auto colon = rest.find(':');
            const std::string candidate = std::string(rest.substr(0, colon)) + "/" + name;
            if (candidate.front() == '/' && ::access(candidate.c_str(), X_OK) == 0)
            {
                return candidate;
            }
            rest = colon == std::string_view::npos ? std::string_view{} : rest.substr(colon + 1);
        }
        return {};
    }
}
