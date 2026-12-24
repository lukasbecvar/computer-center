#pragma once

#include <string>
#include <vector>

namespace computer_center
{
    struct CliOptions
    {
        bool help = false;
        bool version = false;
        bool minimized = false;
        std::string page; // start on this page
        std::string screenshot; // render one picture without taking over the running instance
        int width = 0; // 0 = from the configuration
        int height = 0;
        int delayMs = 3500; // time to collect data before the picture is taken
        std::string error;
    };

    [[nodiscard]] CliOptions parseCli(const std::vector<std::string>& arguments);
    [[nodiscard]] std::string cliHelp();
}
