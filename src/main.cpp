#include "app/app.hpp"
#include <iostream>

int main(int argc, char** argv)
{
    const auto options = computer_center::parseCli(std::vector<std::string>(argv + 1, argv + argc));
    if (!options.error.empty())
    {
        std::cerr << options.error << "\n\n" << computer_center::cliHelp();
        return 2;
    }
    if (options.help)
    {
        std::cout << computer_center::cliHelp();
        return 0;
    }
    if (options.version)
    {
        std::cout << "computer-center " << COMPUTER_CENTER_VERSION << "\n";
        return 0;
    }
    int result = 1;
    try
    {
        computer_center::App app;
        result = app.run(options);
    }
    catch (const std::exception& error)
    {
        std::cerr << "Computer Center failed: " << error.what() << "\n";
    }
    SDL_Quit();
    return result;
}
