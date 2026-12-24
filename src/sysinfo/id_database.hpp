#pragma once

#include <cstdint>
#include <map>
#include <string>
#include <string_view>
#include <utility>

namespace computer_center::sysinfo
{
    // names from pci.ids and usb.ids; only the requested identifiers are kept
    class IdDatabase
    {
        public:
            void want(std::uint16_t vendor, std::uint16_t device);
            void parse(std::string_view content);
            [[nodiscard]] std::string vendor(std::uint16_t id) const;
            [[nodiscard]] std::string device(std::uint16_t vendor, std::uint16_t device) const;
            // class and subclass of a PCI device
            [[nodiscard]] std::string className(std::uint32_t classId) const;

        private:
            std::map<std::uint16_t, std::string> m_vendors;
            std::map<std::pair<std::uint16_t, std::uint16_t>, std::string> m_devices;
            std::map<std::uint16_t, std::string> m_classes; // (class << 8) | subclass; 0xff as subclass = the class itself
    };
}
