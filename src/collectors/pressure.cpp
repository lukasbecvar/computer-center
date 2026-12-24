#include "collectors/pressure.hpp"
#include "utils/fs.hpp"
#include "utils/parse.hpp"

namespace computer_center::collectors
{
    models::PressureInfo parsePressure(std::string_view content)
    {
        models::PressureInfo info;
        while (!content.empty())
        {
            const auto fields = utils::splitWhitespace(utils::nextLine(content));
            if (fields.size() < 4)
            {
                continue;
            }
            double values[3]{};
            bool ok = true;
            constexpr std::string_view keys[] = {"avg10=", "avg60=", "avg300="};
            for (std::size_t index = 0; index < 3; ++index)
            {
                const auto field = fields[index + 1];
                ok = ok && field.starts_with(keys[index]) && utils::parseDouble(field.substr(keys[index].size()), values[index]);
            }
            if (!ok)
            {
                continue;
            }
            if (fields[0] == "some")
            {
                info.someAvg10 = values[0];
                info.someAvg60 = values[1];
                info.someAvg300 = values[2];
                info.available = true;
            }
            else if (fields[0] == "full")
            {
                info.fullAvg10 = values[0];
                info.fullAvg60 = values[1];
                info.fullAvg300 = values[2];
                info.fullAvailable = true;
            }
        }
        return info;
    }

    models::PressureInfo readPressure(const std::string& path)
    {
        // kernels booted with psi=0 expose the file but fail the read
        const auto content = utils::readFile(path, 4096);
        return content.has_value() ? parsePressure(*content) : models::PressureInfo{};
    }
}
