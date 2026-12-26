#include "sysinfo/journal.hpp"
#include "platform/process.hpp"
#include "utils/parse.hpp"
#include <algorithm>
#include <nlohmann/json.hpp>

namespace computer_center::sysinfo
{
    namespace
    {
        // the words as one regular expression, everything in them is meant literally
        std::string pattern(const std::string& text)
        {
            std::string result;
            for (auto word : utils::splitWhitespace(text))
            {
                const bool without = word.size() > 1 && word.front() == '-';
                if (without)
                {
                    word.remove_prefix(1);
                }
                result += without ? "(?!.*" : "(?=.*";
                for (const char c : word)
                {
                    const auto byte = static_cast<unsigned char>(c);
                    const bool plain = byte >= 0x80 || (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
                    result += plain ? "" : "\\";
                    result += c;
                }
                result += ")";
            }
            return result.empty() ? result : "(?s)^" + result;
        }

        // colours of terminals and other control characters
        std::string cleaned(const std::string& text)
        {
            std::string result;
            result.reserve(text.size());
            for (std::size_t i = 0; i < text.size(); ++i)
            {
                const auto c = static_cast<unsigned char>(text[i]);
                if (c == 0x1B && i + 1 < text.size() && text[i + 1] == '[')
                {
                    i += 2;
                    while (i < text.size() && (text[i] < '@' || text[i] > '~'))
                    {
                        ++i;
                    }
                }
                else if (c == '\n' || c >= 0x20)
                {
                    result += c == 0x7F ? ' ' : text[i];
                }
                else if (c == '\t')
                {
                    result += "    ";
                }
            }
            while (!result.empty() && (result.back() == '\n' || result.back() == ' '))
            {
                result.pop_back();
            }
            return result;
        }

        std::string field(const nlohmann::json& entry, const char* name)
        {
            auto it = entry.find(name);
            if (it == entry.end())
            {
                return {};
            }
            if (it->is_string())
            {
                return it->get<std::string>();
            }
            if (!it->is_array() || it->empty())
            {
                return {};
            }
            if (it->front().is_string())
            {
                return it->front().get<std::string>(); // the field was sent more than once
            }
            // not valid UTF-8, sent as numbers
            std::string bytes;
            for (const auto& byte : *it)
            {
                const int value = byte.is_number_integer() ? byte.get<int>() : '?';
                bytes += value >= 0 && value < 0x80 ? static_cast<char>(value) : '?';
            }
            return bytes;
        }
    }

    const char* priorityName(int priority)
    {
        switch (priority)
        {
            case 0: return "Emergency";
            case 1: return "Alert";
            case 2: return "Critical";
            case 3: return "Error";
            case 4: return "Warning";
            case 5: return "Notice";
            case 7: return "Debug";
            default: return "Info";
        }
    }

    std::vector<std::string> journalArguments(const JournalQuery& query)
    {
        std::vector<std::string> arguments = {
            "journalctl", "--no-pager", "--all", "--output=json",
            "--output-fields=MESSAGE,PRIORITY,SYSLOG_IDENTIFIER,_COMM,_PID,SYSLOG_PID,_SYSTEMD_UNIT,_SYSTEMD_USER_UNIT,_TRANSPORT",
            "--priority=" + std::to_string(std::clamp(query.maxPriority, 0, 7)),
        };
        if (query.period != JournalQuery::Period::Everything)
        {
            arguments.emplace_back(query.period == JournalQuery::Period::ThisStart ? "--boot=0" : "--boot=-1");
        }
        if (query.afterCursor.empty())
        {
            arguments.emplace_back("--reverse");
            arguments.push_back("--lines=" + std::to_string(query.limit));
        }
        else
        {
            arguments.push_back("--after-cursor=" + query.afterCursor);
        }
        if (const std::string expression = pattern(query.text); !expression.empty())
        {
            arguments.push_back("--grep=" + expression);
            arguments.emplace_back("--case-sensitive=no");
        }
        if (query.kernelOnly)
        {
            arguments.emplace_back("_TRANSPORT=kernel"); // --dmesg would imply the current start
        }
        if (!query.source.empty())
        {
            arguments.push_back("SYSLOG_IDENTIFIER=" + query.source);
        }
        return arguments;
    }

    std::vector<JournalEntry> parseJournal(std::string_view output)
    {
        std::vector<JournalEntry> entries;
        while (!output.empty())
        {
            const auto line = utils::nextLine(output);
            const auto json = nlohmann::json::parse(line, nullptr, false);
            if (!json.is_object())
            {
                continue;
            }
            JournalEntry entry;
            if (!utils::parseI64(field(json, "__REALTIME_TIMESTAMP"), entry.timeUs))
            {
                continue;
            }
            std::int64_t priority = 6;
            if (utils::parseI64(field(json, "PRIORITY"), priority))
            {
                entry.priority = static_cast<int>(std::clamp<std::int64_t>(priority, 0, 7));
            }
            entry.source = field(json, "SYSLOG_IDENTIFIER");
            if (entry.source.empty())
            {
                entry.source = field(json, "_COMM");
            }
            if (entry.source.empty())
            {
                entry.source = field(json, "_TRANSPORT");
            }
            entry.unit = field(json, "_SYSTEMD_USER_UNIT");
            if (entry.unit.empty())
            {
                entry.unit = field(json, "_SYSTEMD_UNIT");
            }
            entry.pid = field(json, "_PID");
            if (entry.pid.empty())
            {
                entry.pid = field(json, "SYSLOG_PID");
            }
            entry.message = cleaned(field(json, "MESSAGE"));
            entry.cursor = field(json, "__CURSOR");
            entries.push_back(std::move(entry));
        }
        return entries;
    }

    JournalResult readJournal(const JournalQuery& query, const std::atomic<bool>* cancel)
    {
        JournalResult result;
        const auto process = runProcess(journalArguments(query), cancel, 64U * 1024U * 1024U);
        if (process.cancelled)
        {
            return result;
        }
        if (!process.started)
        {
            result.error = "The program journalctl is missing, this system keeps its log elsewhere";
            return result;
        }
        result.entries = parseJournal(process.output);
        if (!query.afterCursor.empty())
        {
            std::reverse(result.entries.begin(), result.entries.end());
        }
        std::string_view messages = process.error;
        while (!messages.empty())
        {
            const auto line = utils::trim(utils::nextLine(messages));
            if (line.starts_with("Hint:"))
            {
                result.restricted = true;
                break; // the rest explains the hint
            }
            // an exit code alone only means that nothing was found
            if (process.exitCode != 0 && result.entries.empty() && !line.empty() && result.error.empty())
            {
                result.error = line;
            }
        }
        return result;
    }
}
