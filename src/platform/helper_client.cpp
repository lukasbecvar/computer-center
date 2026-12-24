#include "platform/helper_client.hpp"
#include "platform/process.hpp"
#include "utils/fs.hpp"
#include "utils/logger.hpp"
#include <filesystem>
#include <unistd.h>

namespace computer_center
{
    namespace
    {
        std::string helperPath()
        {
            if (utils::pathExists(COMPUTER_CENTER_HELPER_PATH))
            {
                return COMPUTER_CENTER_HELPER_PATH;
            }
            // running from the build directory
            std::error_code error;
            const auto executable = std::filesystem::canonical("/proc/self/exe", error);
            if (!error)
            {
                const auto candidate = executable.parent_path() / "computer-center-helper";
                if (utils::pathExists(candidate.string()))
                {
                    return candidate.string();
                }
            }
            return {};
        }
    }

    HelperResult runHelper(const std::vector<std::string>& arguments, const std::atomic<bool>* cancel)
    {
        HelperResult result;
        const std::string helper = helperPath();
        if (helper.empty())
        {
            result.message = "The helper program is not installed";
            return result;
        }
        std::vector<std::string> command;
        const bool root = ::geteuid() == 0;
        if (!root)
        {
            const std::string pkexec = findProgram("pkexec");
            if (pkexec.empty())
            {
                result.message = "pkexec is missing, install the package polkit";
                return result;
            }
            command.push_back(pkexec);
        }
        command.push_back(helper);
        command.insert(command.end(), arguments.begin(), arguments.end());

        const auto process = runProcess(command, cancel);
        if (!process.started)
        {
            result.message = "Cannot start the helper: " + process.error;
            return result;
        }
        if (process.cancelled)
        {
            result.declined = true;
            result.message = "Cancelled";
            return result;
        }
        // pkexec exit codes, smartctl may return the same numbers as its bit mask but then it has printed something
        //  126: dialog dismissed
        //  127: not authorised
        if (!root && process.output.empty() && (process.exitCode == 126 || process.exitCode == 127))
        {
            result.declined = true;
            result.message = process.exitCode == 126 ? "Authorization was cancelled" : "Authorization failed";
            utils::logInfo("helper not authorised: " + process.error);
            return result;
        }
        result.ok = true;
        result.output = process.output;
        result.exitCode = process.exitCode;
        if (process.output.empty() && process.exitCode != 0)
        {
            result.ok = false;
            result.message = process.error.empty() ? "The helper failed" : process.error;
        }
        return result;
    }
}
