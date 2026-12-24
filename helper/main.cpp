// runs as root through pkexec, so no shell, configuration or environment, only two fixed commands and one validated argument
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <sys/stat.h>
#include <sys/sysmacros.h>
#include <unistd.h>

namespace
{
    int fail(const char* message)
    {
        // the messages are constants from this file, so no JSON escaping is needed
        std::printf("{\"helper_error\":\"%s\"}\n", message);
        return 64;
    }

    // plain kernel names only: no slashes, no dots, no options
    bool isPlainName(const char* name)
    {
        const std::size_t length = std::strlen(name);
        if (length == 0 || length > 32 || std::isalpha(static_cast<unsigned char>(name[0])) == 0)
        {
            return false;
        }
        for (std::size_t i = 0; i < length; ++i)
        {
            if (std::isalnum(static_cast<unsigned char>(name[i])) == 0)
            {
                return false;
            }
        }
        return true;
    }

    // the name must be a physical disk known to the kernel and /dev/<name> must be that very disk
    bool isPhysicalDisk(const std::string& name)
    {
        const std::string base = "/sys/block/" + name;
        struct stat info {};
        if (::stat((base + "/device").c_str(), &info) != 0)
        {
            return false;
        }
        std::FILE* file = std::fopen((base + "/dev").c_str(), "re");
        if (file == nullptr)
        {
            return false;
        }
        unsigned majorNumber = 0;
        unsigned minorNumber = 0;
        const int fields = std::fscanf(file, "%u:%u", &majorNumber, &minorNumber);
        std::fclose(file);
        return fields == 2 && ::lstat(("/dev/" + name).c_str(), &info) == 0 && S_ISBLK(info.st_mode) && major(info.st_rdev) == majorNumber && minor(info.st_rdev) == minorNumber;
    }

    // replaces this process, so the exit status of the tool reaches the caller unchanged
    int execute(const char* const* candidates, const char* const* arguments, const char* missing)
    {
        const char* const environment[] = {"PATH=/usr/sbin:/usr/bin:/sbin:/bin", "LC_ALL=C", nullptr};
        for (; *candidates != nullptr; ++candidates)
        {
            ::execve(*candidates, const_cast<char* const*>(arguments), const_cast<char* const*>(environment));
        }
        return fail(missing);
    }
}

int main(int argc, char** argv)
{
    if (argc == 3 && std::strcmp(argv[1], "smart") == 0)
    {
        if (!isPlainName(argv[2]) || !isPhysicalDisk(argv[2]))
        {
            return fail("Not a physical disk");
        }
        const std::string device = std::string("/dev/") + argv[2];
        const char* const candidates[] = {"/usr/sbin/smartctl", "/usr/bin/smartctl", "/sbin/smartctl", nullptr};
        const char* const arguments[] = {"smartctl", "--json=c", "-x", "-n", "standby", device.c_str(), nullptr};
        return execute(candidates, arguments, "smartctl is not installed (package smartmontools)");
    }
    if (argc == 2 && std::strcmp(argv[1], "memory") == 0)
    {
        const char* const candidates[] = {"/usr/sbin/dmidecode", "/usr/bin/dmidecode", "/sbin/dmidecode", nullptr};
        const char* const arguments[] = {"dmidecode", "-t", "17", nullptr};
        return execute(candidates, arguments, "dmidecode is not installed");
    }
    std::fputs("Usage: computer-center-helper smart <disk> | memory\n", stderr);
    return 64;
}
