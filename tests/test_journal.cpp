// the system log
#include "sysinfo/journal.hpp"
#include <algorithm>
#include <gtest/gtest.h>

using namespace computer_center::sysinfo;

namespace
{
    bool has(const std::vector<std::string>& arguments, const std::string& wanted)
    {
        return std::find(arguments.begin(), arguments.end(), wanted) != arguments.end();
    }
}

TEST(Journal, ParsesEntries)
{
    const auto entries = parseJournal(
        "{\"__REALTIME_TIMESTAMP\":\"1798315729997573\",\"PRIORITY\":\"4\",\"SYSLOG_IDENTIFIER\":\"kernel\",\"_TRANSPORT\":\"kernel\",\"MESSAGE\":\"[UFW BLOCK] IN=wlo1 \",\"__CURSOR\":\"s=1;i=2\"}\n"
        "not json\n"
        "{\"__REALTIME_TIMESTAMP\":\"5000000\",\"_COMM\":\"app\",\"_PID\":\"42\",\"_SYSTEMD_UNIT\":\"app.service\",\"MESSAGE\":\"\\u001b[1;31mred\\u001b[0m\\ttext\\nsecond line\\n\"}\n"
        "{\"__REALTIME_TIMESTAMP\":\"1\",\"PRIORITY\":\"3\",\"MESSAGE\":[104,105,255],\"SYSLOG_IDENTIFIER\":[\"first\",\"second\"]}\n"
        "{\"__REALTIME_TIMESTAMP\":\"1\",\"MESSAGE\":null}\n"
        "{\"MESSAGE\":\"no time\"}\n"
        "{\"__REALTIME_TIMESTAMP\":\"1\",\"MESS");
    ASSERT_EQ(entries.size(), 4U);
    EXPECT_EQ(entries[0].timeUs, 1798315729997573);
    EXPECT_EQ(entries[0].priority, 4);
    EXPECT_EQ(entries[0].source, "kernel");
    EXPECT_EQ(entries[0].message, "[UFW BLOCK] IN=wlo1");
    EXPECT_EQ(entries[0].cursor, "s=1;i=2");
    EXPECT_EQ(entries[1].source, "app");
    EXPECT_EQ(entries[1].pid, "42");
    EXPECT_EQ(entries[1].unit, "app.service");
    EXPECT_EQ(entries[1].priority, 6);
    EXPECT_EQ(entries[1].message, "red    text\nsecond line");
    EXPECT_EQ(entries[2].message, "hi?");
    EXPECT_EQ(entries[2].source, "first");
    EXPECT_EQ(entries[3].message, "");
}

TEST(Journal, BuildsArguments)
{
    JournalQuery query;
    auto arguments = journalArguments(query);
    EXPECT_TRUE(has(arguments, "--boot=0"));
    EXPECT_TRUE(has(arguments, "--reverse"));
    EXPECT_TRUE(has(arguments, "--lines=1000"));
    EXPECT_TRUE(has(arguments, "--priority=7"));

    query.period = JournalQuery::Period::Everything;
    query.maxPriority = 3;
    query.kernelOnly = true;
    query.source = "sshd";
    query.text = "  a.b -[UFW -  P\xC5\x99";
    query.afterCursor = "s=1;i=2";
    arguments = journalArguments(query);
    EXPECT_FALSE(has(arguments, "--boot=0"));
    EXPECT_FALSE(has(arguments, "--reverse")); // would go back from the cursor
    EXPECT_TRUE(has(arguments, "--after-cursor=s=1;i=2"));
    EXPECT_TRUE(has(arguments, "--grep=(?s)^(?=.*a\\.b)(?!.*\\[UFW)(?=.*\\-)(?=.*P\xC5\x99)"));
    EXPECT_TRUE(has(arguments, "_TRANSPORT=kernel"));
    EXPECT_TRUE(has(arguments, "SYSLOG_IDENTIFIER=sshd"));
}
