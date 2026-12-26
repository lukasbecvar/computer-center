#pragma once

#include <atomic>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace computer_center::sysinfo
{
    struct JournalEntry
    {
        std::int64_t timeUs = 0; // since 1970
        int priority = 6; // 0 emergency ... 3 error, 4 warning, 5 notice, 6 info, 7 debug
        std::string source; // program or "kernel"
        std::string unit; // systemd service
        std::string pid;
        std::string message; // may have several lines
        std::string cursor; // position in the journal
    };

    struct JournalQuery
    {
        enum class Period
        {
            ThisStart,
            PreviousStart,
            Everything
        };
        Period period = Period::ThisStart;
        int maxPriority = 7; // this one and everything more serious
        bool kernelOnly = false;
        std::string source; // only this program
        std::string text; // words the message contains, -word for those it must not contain
        std::string afterCursor; // only newer entries
        std::size_t limit = 1000; // the newest ones; not used with a cursor
    };

    struct JournalResult
    {
        std::vector<JournalEntry> entries; // newest first
        std::string error;
        bool restricted = false; // the user may see only their own messages
    };

    [[nodiscard]] std::vector<std::string> journalArguments(const JournalQuery& query);
    // output of journalctl -o json, in its order; broken lines are skipped
    [[nodiscard]] std::vector<JournalEntry> parseJournal(std::string_view output);
    // blocks, a search through everything can take seconds
    [[nodiscard]] JournalResult readJournal(const JournalQuery& query, const std::atomic<bool>* cancel = nullptr);
    [[nodiscard]] const char* priorityName(int priority);
}
