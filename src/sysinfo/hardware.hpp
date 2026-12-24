#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace computer_center::sysinfo
{
    // empty strings and missing optionals mean "not available", the UI shows N/A
    struct BoardInfo
    {
        std::string systemVendor;
        std::string systemName;
        std::string systemVersion;
        std::string boardVendor;
        std::string boardName;
        std::string boardVersion;
        std::string chassis;
        std::string biosVendor;
        std::string biosVersion;
        std::string biosDate;
    };

    struct CpuCache
    {
        int level = 0;
        std::string type; // Data, Instruction, Unified
        std::uint64_t bytes = 0; // of one instance
        int instances = 0;
    };

    struct CpuInfo
    {
        std::string model;
        std::string vendor;
        int sockets = 0;
        int cores = 0;
        int threads = 0;
        std::optional<double> minMhz;
        std::optional<double> maxMhz;
        std::string family;
        std::string stepping;
        std::string microcode;
        std::string governor;
        std::string driver;
        bool virtualization = false;
        std::vector<CpuCache> caches;
        std::vector<std::string> features; // well known instruction sets
    };

    struct PciDevice
    {
        std::string slot; // 0000:01:00.0
        std::string className;
        std::string vendor;
        std::string device;
        std::string driver;
        std::uint32_t classId = 0;
        std::uint16_t vendorId = 0;
        std::uint16_t deviceId = 0;
    };

    struct UsbDevice
    {
        std::string port; // 1-2.3
        std::string vendor;
        std::string product;
        std::string driver;
        std::string speed;
        std::uint16_t vendorId = 0;
        std::uint16_t productId = 0;
        bool hub = false;
    };

    struct Battery
    {
        std::string name; // BAT0
        std::string model;
        std::string vendor;
        std::string technology;
        std::string status;
        bool peripheral = false; // mouse, keyboard, ...
        std::optional<double> chargePercent;
        std::optional<double> healthPercent; // full charge compared with the design
        std::optional<double> energyFullWh;
        std::optional<double> energyDesignWh;
        std::optional<double> powerW;
        std::optional<double> voltageV;
        std::optional<std::uint64_t> cycles;
    };

    struct GpuDevice
    {
        std::string name;
        std::string slot;
        std::string driver;
        std::string driverVersion;
        std::string link; // PCIe generation and width
        std::optional<std::uint64_t> memoryBytes;
    };

    struct HardwareInfo
    {
        BoardInfo board;
        CpuInfo cpu;
        std::vector<GpuDevice> gpus;
        std::vector<PciDevice> pci;
        std::vector<UsbDevice> usb;
        std::vector<Battery> batteries;
        std::uint64_t memoryBytes = 0;
        bool idDatabase = false; // hwdata is installed
    };

    // where to look; tests point this at a temporary folder
    struct Roots
    {
        std::string sys = "/sys";
        std::string proc = "/proc";
        std::string etc = "/etc";
        std::vector<std::string> hwdata = {"/usr/share/hwdata", "/usr/share/misc"};
    };

    [[nodiscard]] HardwareInfo readHardware(const Roots& roots = {});
    [[nodiscard]] CpuInfo readCpuInfo(const Roots& roots = {});
    [[nodiscard]] std::vector<Battery> readBatteries(const Roots& roots = {});

    struct MemoryModule
    {
        std::string locator;
        std::string bank;
        std::string size; // "16 GB", empty slot = ""
        std::string type; // DDR5
        std::string formFactor;
        std::string speed;
        std::string configuredSpeed;
        std::string manufacturer;
        std::string partNumber;
        std::string voltage;
        int rank = 0;
        [[nodiscard]] bool empty() const { return size.empty(); }
    };
    // output of "dmidecode -t 17"; includes empty slots
    [[nodiscard]] std::vector<MemoryModule> parseMemoryModules(std::string_view output);
}
