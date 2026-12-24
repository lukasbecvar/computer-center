#pragma once

#include <atomic>
#include <string>
#include <vector>

namespace computer_center
{
    struct HelperResult
    {
        bool ok = false; // the helper ran; output and exit_code are valid
        bool declined = false; // the user closed or failed the password dialog
        std::string message; // why it did not run
        std::string output;
        int exitCode = -1;
    };

    // privileged helper through pkexec, waits for it including the password dialog, worker threads only
    [[nodiscard]] HelperResult runHelper(const std::vector<std::string>& arguments, const std::atomic<bool>* cancel = nullptr);
}
