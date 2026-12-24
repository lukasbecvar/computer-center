#include "sysinfo/id_database.hpp"
#include "utils/parse.hpp"
#include <charconv>

namespace computer_center::sysinfo
{
    namespace
    {
        // "10de  NVIDIA Corporation"
        bool splitEntry(std::string_view line, std::size_t digits, std::uint16_t& id, std::string_view& name)
        {
            if (line.size() < digits + 2 || line[digits] != ' ')
            {
                return false;
            }
            const auto result = std::from_chars(line.data(), line.data() + digits, id, 16);
            if (result.ec != std::errc{} || result.ptr != line.data() + digits)
            {
                return false;
            }
            name = utils::trim(line.substr(digits));
            return true;
        }
    }

    void IdDatabase::want(std::uint16_t vendor, std::uint16_t device)
    {
        m_vendors.try_emplace(vendor);
        m_devices.try_emplace({vendor, device});
    }

    void IdDatabase::parse(std::string_view content)
    {
        enum class Section { Vendors, Classes, Other };
        Section section = Section::Vendors;
        std::uint16_t parent = 0;
        while (!content.empty())
        {
            const std::string_view line = utils::nextLine(content);
            if (line.empty() || line.front() == '#')
            {
                continue;
            }
            std::uint16_t id = 0;
            std::string_view name;
            if (line.front() != '\t')
            {
                if (line.starts_with("C ") && splitEntry(line.substr(2), 2, id, name))
                {
                    section = Section::Classes;
                    parent = id;
                    m_classes[static_cast<std::uint16_t>(id << 8 | 0xFF)] = std::string(name);
                }
                else if (splitEntry(line, 4, id, name))
                {
                    section = Section::Vendors;
                    parent = id;
                    if (const auto it = m_vendors.find(id); it != m_vendors.end())
                    {
                        it->second = std::string(name);
                    }
                }
                else
                {
                    section = Section::Other; // HID usages and similar lists of usb.ids
                }
                continue;
            }
            if (line.size() < 2 || line[1] == '\t')
            {
                continue; // subsystems
            }
            if (section == Section::Vendors && splitEntry(line.substr(1), 4, id, name))
            {
                if (const auto it = m_devices.find({parent, id}); it != m_devices.end())
                {
                    it->second = std::string(name);
                }
            }
            else if (section == Section::Classes && splitEntry(line.substr(1), 2, id, name))
            {
                m_classes[static_cast<std::uint16_t>(parent << 8 | id)] = std::string(name);
            }
        }
    }

    std::string IdDatabase::vendor(std::uint16_t id) const
    {
        const auto it = m_vendors.find(id);
        return it != m_vendors.end() ? it->second : std::string{};
    }

    std::string IdDatabase::device(std::uint16_t vendor, std::uint16_t device) const
    {
        const auto it = m_devices.find({vendor, device});
        return it != m_devices.end() ? it->second : std::string{};
    }

    std::string IdDatabase::className(std::uint32_t classId) const
    {
        const auto subclass = static_cast<std::uint16_t>(classId >> 8);
        auto it = m_classes.find(subclass);
        if (it == m_classes.end())
        {
            it = m_classes.find(static_cast<std::uint16_t>(subclass | 0xFF));
        }
        return it != m_classes.end() ? it->second : std::string{};
    }
}
