#include "sysinfo/hardware.hpp"
#include "sysinfo/id_database.hpp"
#include "utils/fs.hpp"
#include "utils/parse.hpp"
#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <map>
#include <set>

namespace computer_center::sysinfo
{
    namespace fs = std::filesystem;

    namespace
    {
        std::string readText(const fs::path& path)
        {
            return utils::readTrimmedFile(path.string()).value_or("");
        }

        std::vector<fs::path> children(const fs::path& directory)
        {
            std::vector<fs::path> result;
            std::error_code error;
            for (fs::directory_iterator it(directory, error), end; !error && it != end; it.increment(error))
            {
                result.push_back(it->path());
            }
            std::sort(result.begin(), result.end());
            return result;
        }

        std::uint32_t readHex(const fs::path& path)
        {
            std::string text = readText(path);
            if (text.starts_with("0x"))
            {
                text.erase(0, 2);
            }
            std::uint32_t value = 0;
            std::from_chars(text.data(), text.data() + text.size(), value, 16);
            return value;
        }

        std::string linkName(const fs::path& path)
        {
            const auto target = utils::readSymlink(path.string());
            return target.has_value() ? fs::path(*target).filename().string() : std::string{};
        }

        std::string hex4(std::uint32_t value)
        {
            char text[16];
            std::snprintf(text, sizeof(text), "%04x", value & 0xFFFFU);
            return text;
        }

        // manufacturers often leave the fields of the firmware tables unfilled
        std::string dmi(const Roots& roots, const char* name)
        {
            const std::string value = readText(fs::path(roots.sys) / "class/dmi/id" / name);
            for (const char* placeholder : {"to be filled", "default string", "system product name", "system manufacturer", "system version", "not specified", "not applicable", "o.e.m.", "invalid"})
            {
                if (utils::containsCaseInsensitive(value, placeholder))
                {
                    return {};
                }
            }
            return value;
        }

        std::string chassisName(const std::string& code)
        {
            static const std::map<std::string, const char*> names = {
                {"3", "Desktop"}, {"4", "Low profile desktop"}, {"5", "Pizza box"}, {"6", "Mini tower"}, {"7", "Tower"}, {"8", "Portable"}, {"9", "Laptop"}, {"10", "Notebook"}, {"11", "Handheld"}, {"13", "All in one"}, {"14", "Sub notebook"},
                {"17", "Server"}, {"23", "Rack mount"}, {"28", "Blade"}, {"30", "Tablet"}, {"31", "Convertible"}, {"32", "Detachable"}, {"35", "Mini PC"}, {"36", "Stick PC"}};
            const auto it = names.find(code);
            return it != names.end() ? it->second : "";
        }

        BoardInfo readBoard(const Roots& roots)
        {
            BoardInfo board;
            board.systemVendor = dmi(roots, "sys_vendor");
            board.systemName = dmi(roots, "product_name");
            board.systemVersion = dmi(roots, "product_version");
            board.boardVendor = dmi(roots, "board_vendor");
            board.boardName = dmi(roots, "board_name");
            board.boardVersion = dmi(roots, "board_version");
            board.chassis = chassisName(dmi(roots, "chassis_type"));
            board.biosVendor = dmi(roots, "bios_vendor");
            board.biosVersion = dmi(roots, "bios_version");
            board.biosDate = dmi(roots, "bios_date");
            return board;
        }

        std::uint64_t parseCacheSize(std::string text)
        {
            std::uint64_t factor = 1;
            if (!text.empty() && (text.back() == 'K' || text.back() == 'M'))
            {
                factor = text.back() == 'K' ? 1024U : 1024U * 1024U;
                text.pop_back();
            }
            std::uint64_t value = 0;
            return utils::parseU64(text, value) ? value * factor : 0;
        }

        std::vector<std::string> knownFeatures(const std::set<std::string_view>& flags)
        {
            constexpr std::pair<std::string_view, const char*> known[] = {
                {"sse2", "SSE2"}, {"pni", "SSE3"}, {"ssse3", "SSSE3"}, {"sse4_1", "SSE4.1"}, {"sse4_2", "SSE4.2"}, {"avx", "AVX"}, {"avx2", "AVX2"}, {"fma", "FMA"}, {"avx512f", "AVX-512"}, {"avx_vnni", "AVX-VNNI"},
                {"amx_tile", "AMX"}, {"aes", "AES"}, {"sha_ni", "SHA"}, {"bmi2", "BMI2"}, {"f16c", "F16C"}, {"rdrand", "RDRAND"}, {"vmx", "VT-x"}, {"svm", "AMD-V"},
                {"asimd", "NEON"}, {"sve", "SVE"}, {"sha2", "SHA2"}, {"crc32", "CRC32"}};
            std::vector<std::string> result;
            for (const auto& [flag, name] : known)
            {
                if (flags.contains(flag))
                {
                    result.emplace_back(name);
                }
            }
            return result;
        }

        std::vector<CpuCache> readCaches(const fs::path& cpus)
        {
            // the same cache is listed below every CPU that shares it
            std::map<std::tuple<int, std::string, std::uint64_t>, std::set<std::string>> groups;
            for (const auto& cpu : children(cpus))
            {
                const std::string name = cpu.filename().string();
                if (!name.starts_with("cpu") || name.size() < 4 || name[3] < '0' || name[3] > '9')
                {
                    continue;
                }
                for (const auto& index : children(cpu / "cache"))
                {
                    const auto level = utils::readU64File((index / "level").string());
                    const std::uint64_t bytes = parseCacheSize(readText(index / "size"));
                    if (level.has_value() && bytes > 0)
                    {
                        groups[{static_cast<int>(*level), readText(index / "type"), bytes}].insert(readText(index / "shared_cpu_list"));
                    }
                }
            }
            std::vector<CpuCache> caches;
            for (const auto& [key, shared] : groups)
            {
                caches.push_back(CpuCache{std::get<0>(key), std::get<1>(key), std::get<2>(key), static_cast<int>(shared.size())});
            }
            return caches;
        }

        std::vector<PciDevice> readPci(const Roots& roots, bool& haveNames)
        {
            std::vector<PciDevice> devices;
            IdDatabase names;
            for (const auto& path : children(fs::path(roots.sys) / "bus/pci/devices"))
            {
                PciDevice device;
                device.slot = path.filename().string();
                device.classId = readHex(path / "class");
                device.vendorId = static_cast<std::uint16_t>(readHex(path / "vendor"));
                device.deviceId = static_cast<std::uint16_t>(readHex(path / "device"));
                device.driver = linkName(path / "driver");
                names.want(device.vendorId, device.deviceId);
                devices.push_back(std::move(device));
            }
            for (const auto& directory : roots.hwdata)
            {
                if (const auto content = utils::readFile(directory + "/pci.ids", 16U * 1024U * 1024U); content.has_value())
                {
                    names.parse(*content);
                    haveNames = true;
                    break;
                }
            }
            for (auto& device : devices)
            {
                device.vendor = names.vendor(device.vendorId);
                device.device = names.device(device.vendorId, device.deviceId);
                device.className = names.className(device.classId);
                if (device.vendor.empty())
                {
                    device.vendor = "Vendor " + hex4(device.vendorId);
                }
                if (device.device.empty())
                {
                    device.device = "Device " + hex4(device.deviceId);
                }
                if (device.className.empty())
                {
                    device.className = "Class " + hex4(device.classId >> 8);
                }
            }
            return devices;
        }

        std::string usbSpeed(const std::string& megabits)
        {
            static const std::map<std::string, const char*> names = {{"1.5", "1.5 Mb/s"}, {"12", "12 Mb/s"}, {"480", "480 Mb/s"}, {"5000", "5 Gb/s"}, {"10000", "10 Gb/s"}, {"20000", "20 Gb/s"}};
            const auto it = names.find(megabits);
            return it != names.end() ? it->second : (megabits.empty() ? "" : megabits + " Mb/s");
        }

        std::vector<UsbDevice> readUsb(const Roots& roots)
        {
            std::vector<UsbDevice> devices;
            IdDatabase names;
            const fs::path base = fs::path(roots.sys) / "bus/usb/devices";
            for (const auto& path : children(base))
            {
                const std::string port = path.filename().string();
                if (port.find(':') != std::string::npos || !utils::pathExists((path / "idVendor").string()))
                {
                    continue; // interfaces
                }
                UsbDevice device;
                device.port = port;
                device.vendorId = static_cast<std::uint16_t>(readHex(path / "idVendor"));
                device.productId = static_cast<std::uint16_t>(readHex(path / "idProduct"));
                device.vendor = readText(path / "manufacturer");
                device.product = readText(path / "product");
                device.speed = usbSpeed(readText(path / "speed"));
                device.hub = readText(path / "bDeviceClass") == "09";
                // drivers are bound to the interfaces, not to the device
                std::set<std::string> drivers;
                for (const auto& interface : children(path))
                {
                    if (interface.filename().string().starts_with(port + ":"))
                    {
                        if (const auto driver = linkName(interface / "driver"); !driver.empty())
                        {
                            drivers.insert(driver);
                        }
                    }
                }
                for (const auto& driver : drivers)
                {
                    device.driver += (device.driver.empty() ? "" : ", ") + driver;
                }
                names.want(device.vendorId, device.productId);
                devices.push_back(std::move(device));
            }
            for (const auto& directory : roots.hwdata)
            {
                if (const auto content = utils::readFile(directory + "/usb.ids", 16U * 1024U * 1024U); content.has_value())
                {
                    names.parse(*content);
                    break;
                }
            }
            for (auto& device : devices)
            {
                if (const auto vendor = names.vendor(device.vendorId); !vendor.empty())
                {
                    device.vendor = vendor;
                }
                if (const auto product = names.device(device.vendorId, device.productId); !product.empty() && (device.product.empty() || device.hub))
                {
                    device.product = product;
                }
                if (device.vendor.empty())
                {
                    device.vendor = "Vendor " + hex4(device.vendorId);
                }
                if (device.product.empty())
                {
                    device.product = "Device " + hex4(device.productId);
                }
            }
            return devices;
        }

        std::string pcieLink(const fs::path& device)
        {
            const std::string speed = readText(device / "max_link_speed"); // "16.0 GT/s PCIe"
            const std::string width = readText(device / "max_link_width");
            static const std::map<std::string, const char*> generations = {{"2.5", "1.0"}, {"5.0", "2.0"}, {"8.0", "3.0"}, {"16.0", "4.0"}, {"32.0", "5.0"}, {"64.0", "6.0"}};
            const auto it = generations.find(speed.substr(0, speed.find(' ')));
            if (it == generations.end() || width.empty() || width == "0" || width == "255")
            {
                return {};
            }
            return std::string("PCIe ") + it->second + " x" + width;
        }

        std::vector<GpuDevice> readGpus(const Roots& roots, const std::vector<PciDevice>& pci)
        {
            std::vector<GpuDevice> gpus;
            for (const auto& device : pci)
            {
                if (device.classId >> 16 != 0x03)
                {
                    continue;
                }
                const fs::path path = fs::path(roots.sys) / "bus/pci/devices" / device.slot;
                GpuDevice gpu;
                // "AD107M [GeForce RTX 4060 Max-Q / Mobile]" -> the marketing name
                gpu.name = device.device;
                const auto open = gpu.name.find('[');
                const auto close = gpu.name.rfind(']');
                if (open != std::string::npos && close != std::string::npos && close > open + 1)
                {
                    gpu.name = gpu.name.substr(open + 1, close - open - 1);
                }
                std::string vendor = device.vendor;
                if (vendor.starts_with("NVIDIA"))
                {
                    vendor = "NVIDIA";
                }
                else if (vendor.starts_with("Advanced Micro Devices"))
                {
                    vendor = "AMD";
                }
                else if (vendor.starts_with("Intel"))
                {
                    vendor = "Intel";
                }
                gpu.name = vendor + " " + gpu.name;
                gpu.slot = device.slot;
                gpu.driver = device.driver;
                if (!device.driver.empty())
                {
                    gpu.driverVersion = readText(fs::path(roots.sys) / "module" / device.driver / "version");
                }
                gpu.link = pcieLink(path);
                gpu.memoryBytes = utils::readU64File((path / "mem_info_vram_total").string());
                gpus.push_back(std::move(gpu));
            }
            return gpus;
        }
    }

    CpuInfo readCpuInfo(const Roots& roots)
    {
        CpuInfo cpu;
        std::set<std::string> packages;
        std::set<std::pair<std::string, std::string>> cores;
        const std::string content = utils::readFile(roots.proc + "/cpuinfo", 16U * 1024U * 1024U).value_or("");
        std::string_view rest = content;
        std::set<std::string_view> flags;
        while (!rest.empty())
        {
            const auto line = utils::nextLine(rest);
            const auto colon = line.find(':');
            if (colon == std::string_view::npos)
            {
                continue;
            }
            const auto key = utils::trim(line.substr(0, colon));
            const auto value = utils::trim(line.substr(colon + 1));
            const auto first = [value](std::string& target)
            {
                if (target.empty())
                {
                    target = std::string(value);
                }
            };
            if (key == "processor")
            {
                ++cpu.threads;
            }
            else if (key == "model name" || key == "Model")
            {
                first(cpu.model);
            }
            else if (key == "vendor_id" || key == "CPU implementer")
            {
                first(cpu.vendor);
            }
            else if (key == "cpu family")
            {
                first(cpu.family);
            }
            else if (key == "stepping")
            {
                first(cpu.stepping);
            }
            else if (key == "microcode")
            {
                first(cpu.microcode);
            }
            else if ((key == "flags" || key == "Features") && flags.empty())
            {
                const auto words = utils::splitWhitespace(value);
                flags.insert(words.begin(), words.end());
            }
        }
        cpu.features = knownFeatures(flags);
        cpu.virtualization = flags.contains("vmx") || flags.contains("svm");

        const fs::path base = fs::path(roots.sys) / "devices/system/cpu";
        for (const auto& path : children(base))
        {
            const std::string package = readText(path / "topology/physical_package_id");
            const std::string core = readText(path / "topology/core_id");
            if (!package.empty() && !core.empty())
            {
                packages.insert(package);
                // clusters may repeat the core numbers, the sibling list never does
                cores.emplace(package, readText(path / "topology/thread_siblings_list") + "/" + core);
            }
        }
        cpu.sockets = static_cast<int>(packages.size());
        cpu.cores = static_cast<int>(cores.size());
        double low = 0.0;
        double high = 0.0;
        for (const auto& path : children(base / "cpufreq"))
        {
            const auto minimum = utils::readU64File((path / "cpuinfo_min_freq").string());
            const auto maximum = utils::readU64File((path / "cpuinfo_max_freq").string());
            if (minimum.has_value() && (low == 0.0 || static_cast<double>(*minimum) < low))
            {
                low = static_cast<double>(*minimum);
            }
            high = std::max(high, static_cast<double>(maximum.value_or(0)));
        }
        if (low > 0.0)
        {
            cpu.minMhz = low / 1000.0;
        }
        if (high > 0.0)
        {
            cpu.maxMhz = high / 1000.0;
        }
        cpu.governor = readText(base / "cpu0/cpufreq/scaling_governor");
        cpu.driver = readText(base / "cpu0/cpufreq/scaling_driver");
        cpu.caches = readCaches(base);
        return cpu;
    }

    std::vector<Battery> readBatteries(const Roots& roots)
    {
        std::vector<Battery> batteries;
        for (const auto& path : children(fs::path(roots.sys) / "class/power_supply"))
        {
            if (readText(path / "type") != "Battery")
            {
                continue;
            }
            const auto number = [&path](const char* name) -> std::optional<double>
            {
                std::int64_t value = 0;
                return utils::parseI64(readText(path / name), value) ? std::optional<double>(static_cast<double>(value)) : std::nullopt;
            };
            Battery battery;
            battery.name = path.filename().string();
            battery.model = readText(path / "model_name");
            battery.vendor = readText(path / "manufacturer");
            battery.technology = readText(path / "technology");
            battery.status = readText(path / "status");
            battery.peripheral = readText(path / "scope") == "Device";
            battery.chargePercent = number("capacity");
            if (const auto cycles = number("cycle_count"); cycles.has_value() && *cycles > 0.0)
            {
                battery.cycles = static_cast<std::uint64_t>(*cycles);
            }
            const auto voltage = number("voltage_now");
            if (voltage.has_value())
            {
                battery.voltageV = *voltage / 1e6;
            }
            // the kernel reports either energy (uWh) or charge (uAh)
            const double volts = (number("voltage_min_design").value_or(voltage.value_or(0.0))) / 1e6;
            const auto energy = [&](const char* energyName, const char* chargeName) -> std::optional<double>
            {
                if (const auto value = number(energyName))
                {
                    return *value / 1e6;
                }
                const auto value = number(chargeName);
                return value.has_value() && volts > 0.0 ? std::optional<double>(*value / 1e6 * volts) : std::nullopt;
            };
            battery.energyFullWh = energy("energy_full", "charge_full");
            battery.energyDesignWh = energy("energy_full_design", "charge_full_design");
            if (battery.energyFullWh.has_value() && battery.energyDesignWh.value_or(0.0) > 0.0)
            {
                battery.healthPercent = *battery.energyFullWh / *battery.energyDesignWh * 100.0;
            }
            if (const auto power = number("power_now"))
            {
                battery.powerW = std::fabs(*power) / 1e6;
            }
            else if (const auto current = number("current_now"); current.has_value() && voltage.has_value())
            {
                battery.powerW = std::fabs(*current) / 1e6 * *voltage / 1e6;
            }
            batteries.push_back(std::move(battery));
        }
        return batteries;
    }

    HardwareInfo readHardware(const Roots& roots)
    {
        HardwareInfo info;
        info.board = readBoard(roots);
        info.cpu = readCpuInfo(roots);
        info.pci = readPci(roots, info.idDatabase);
        info.gpus = readGpus(roots, info.pci);
        info.usb = readUsb(roots);
        info.batteries = readBatteries(roots);
        const std::string meminfo = utils::readFile(roots.proc + "/meminfo").value_or("");
        std::string_view rest = meminfo;
        while (!rest.empty())
        {
            const auto fields = utils::splitWhitespace(utils::nextLine(rest));
            std::uint64_t kilobytes = 0;
            if (fields.size() >= 2 && fields[0] == "MemTotal:" && utils::parseU64(fields[1], kilobytes))
            {
                info.memoryBytes = kilobytes * 1024U;
                break;
            }
        }
        return info;
    }

    std::vector<MemoryModule> parseMemoryModules(std::string_view output)
    {
        std::vector<MemoryModule> modules;
        bool inside = false;
        while (!output.empty())
        {
            const auto line = utils::nextLine(output);
            if (line.empty() || (line.front() != '\t' && line.front() != ' '))
            {
                // structures start with an unindented line: "Memory Device"
                inside = line.starts_with("Memory Device") && !line.starts_with("Memory Device Mapped");
                if (inside)
                {
                    modules.emplace_back();
                }
                continue;
            }
            const auto colon = line.find(':');
            if (!inside || colon == std::string_view::npos)
            {
                continue;
            }
            const auto key = utils::trim(line.substr(0, colon));
            const auto value = utils::trim(line.substr(colon + 1));
            if (value.empty() || value == "Unknown" || value == "Not Specified" || value == "None" || value == "No Module Installed" || value == "Undefined")
            {
                continue;
            }
            auto& module = modules.back();
            const std::string text(value);
            if (key == "Locator")
            {
                module.locator = text;
            }
            else if (key == "Bank Locator")
            {
                module.bank = text;
            }
            else if (key == "Size")
            {
                module.size = text;
            }
            else if (key == "Type")
            {
                module.type = text;
            }
            else if (key == "Form Factor")
            {
                module.formFactor = text;
            }
            else if (key == "Speed")
            {
                module.speed = text;
            }
            else if (key == "Configured Memory Speed" || key == "Configured Clock Speed")
            {
                module.configuredSpeed = text;
            }
            else if (key == "Manufacturer")
            {
                module.manufacturer = text;
            }
            else if (key == "Part Number")
            {
                module.partNumber = text;
            }
            else if (key == "Configured Voltage")
            {
                module.voltage = text;
            }
            else if (key == "Rank")
            {
                std::uint64_t rank = 0;
                module.rank = utils::parseU64(value, rank) && rank < 100 ? static_cast<int>(rank) : 0;
            }
        }
        return modules;
    }
}
