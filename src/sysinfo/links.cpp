#include "sysinfo/links.hpp"
#include "utils/fs.hpp"
#include "utils/parse.hpp"
#include <algorithm>
#include <arpa/inet.h>
#include <filesystem>
#include <ifaddrs.h>
#include <net/if.h>
#include <netinet/in.h>

namespace computer_center::sysinfo
{
    namespace
    {
        namespace fs = std::filesystem;

        std::string kindOf(const std::string& path)
        {
            if (utils::pathExists(path + "/wireless") || utils::pathExists(path + "/phy80211"))
            {
                return "Wi-Fi";
            }
            if (utils::pathExists(path + "/bridge"))
            {
                return "Bridge";
            }
            if (utils::pathExists(path + "/tun_flags"))
            {
                return "Tunnel";
            }
            const std::string type = utils::readTrimmedFile(path + "/type").value_or("");
            if (type == "772")
            {
                return "Loopback";
            }
            if (type == "65534")
            {
                return "Tunnel"; // e.g. WireGuard
            }
            return utils::pathExists(path + "/device") ? "Ethernet" : "Virtual";
        }

        void addAddresses(std::map<std::string, NetworkLink>& links)
        {
            ifaddrs* list = nullptr;
            if (::getifaddrs(&list) != 0)
            {
                return;
            }
            for (const ifaddrs* item = list; item != nullptr; item = item->ifa_next)
            {
                const auto link = links.find(item->ifa_name);
                if (item->ifa_addr == nullptr || link == links.end())
                {
                    continue;
                }
                char text[INET6_ADDRSTRLEN] = "";
                auto& addresses = link->second.addresses;
                if (item->ifa_addr->sa_family == AF_INET)
                {
                    const auto* address = reinterpret_cast<const sockaddr_in*>(item->ifa_addr);
                    if (::inet_ntop(AF_INET, &address->sin_addr, text, sizeof(text)) != nullptr)
                    {
                        // before the IPv6 ones
                        addresses.insert(std::find_if(addresses.begin(), addresses.end(), [](const std::string& other) { return other.find(':') != std::string::npos; }), text);
                    }
                }
                else if (item->ifa_addr->sa_family == AF_INET6)
                {
                    const auto* address = reinterpret_cast<const sockaddr_in6*>(item->ifa_addr);
                    if (IN6_IS_ADDR_LINKLOCAL(&address->sin6_addr) == 0 && ::inet_ntop(AF_INET6, &address->sin6_addr, text, sizeof(text)) != nullptr)
                    {
                        addresses.emplace_back(text);
                    }
                }
            }
            ::freeifaddrs(list);
        }
    }

    std::map<std::string, NetworkLink> readNetworkLinks(const Roots& roots)
    {
        std::map<std::string, NetworkLink> links;
        std::error_code error;
        for (fs::directory_iterator it(roots.sys + "/class/net", error), end; !error && it != end; it.increment(error))
        {
            const std::string path = it->path().string();
            NetworkLink link;
            link.kind = kindOf(path);
            link.mac = utils::readTrimmedFile(path + "/address").value_or("");
            std::int64_t speed = 0;
            // Wi-Fi and disconnected cables refuse the read or report -1
            if (const auto text = utils::readTrimmedFile(path + "/speed"); text.has_value() && utils::parseI64(*text, speed) && speed > 0 && speed < 10'000'000)
            {
                link.speedMbit = static_cast<int>(speed);
            }
            links.emplace(it->path().filename().string(), std::move(link));
        }
        addAddresses(links);
        return links;
    }
}
