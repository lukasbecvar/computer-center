#pragma once

#include <atomic>
#include <cstddef>
#include <string>
#include <vector>

namespace computer_center
{
    struct ProcessResult
    {
        bool started = false;
        bool cancelled = false;
        int exitCode = -1; // 128 + signal when the program was killed
        std::string output; // standard output
        std::string error; // standard error, or why it did not start
    };

    /**
      run a program without a shell and collect its output, blocks so only for workers
       cancel: terminates the program once set
     */
    [[nodiscard]] ProcessResult runProcess(const std::vector<std::string>& arguments, const std::atomic<bool>* cancel = nullptr, std::size_t maxOutput = 16U * 1024U * 1024U);
    // starts a detached program, for example xdg-open
    bool launchDetached(const std::vector<std::string>& arguments);
    // absolute path of a program in PATH or the sbin directories, empty when missing
    [[nodiscard]] std::string findProgram(const std::string& name);
}
