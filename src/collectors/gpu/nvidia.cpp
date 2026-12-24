#include "collectors/gpu/provider.hpp"
#include "collectors/gpu/sysfs_gpu.hpp"
#include <algorithm>
#include <cctype>
#include <cstring>
#include <map>
#include <optional>
#include <string>
#include <vector>
#include <dlfcn.h>

namespace computer_center::collectors::gpu
{
    namespace
    {
        using NvmlReturnT = int;
        using NvmlDeviceT = void*;
        constexpr int kNvmlSuccess = 0;
        constexpr int kNvmlTemperatureGpu = 0;
        constexpr int kNvmlClockGraphics = 0;
        constexpr int kNvmlClockMemory = 2;

        struct NvmlUtilization
        {
            unsigned int gpu{0};
            unsigned int memory{0};
        };

        struct NvmlMemory
        {
            unsigned long long total{0};
            unsigned long long free{0};
            unsigned long long used{0};
        };

        // nvmlPciInfo_t
        struct NvmlPciInfo
        {
            char busIdLegacy[16]{};
            unsigned int domain{0};
            unsigned int bus{0};
            unsigned int device{0};
            unsigned int pciDeviceId{0};
            unsigned int pciSubsystemId{0};
            char busId[32]{};
        };

        class NvidiaProvider final : public GpuProvider
        {
            public:
                NvidiaProvider() = default;
                ~NvidiaProvider() override { shutdown(); }
                NvidiaProvider(const NvidiaProvider&) = delete;
                NvidiaProvider& operator=(const NvidiaProvider&) = delete;
                [[nodiscard]] std::string_view name() const noexcept override { return "NVML"; }
                [[nodiscard]] std::string_view vendor() const noexcept override { return "NVIDIA"; }
                [[nodiscard]] bool initialize() override
                {
                    if (m_library != nullptr)
                    {
                        return true;
                    }
                    constexpr const char* candidates[] =
                    {
                        "libnvidia-ml.so.1", "libnvidia-ml.so", "/usr/lib/x86_64-linux-gnu/libnvidia-ml.so.1", "/usr/lib64/libnvidia-ml.so.1", "/usr/lib/libnvidia-ml.so.1"
                    };
                    for (const char* candidate : candidates)
                    {
                        m_library = ::dlopen(candidate, RTLD_NOW | RTLD_LOCAL);
                        if (m_library != nullptr)
                        {
                            break;
                        }
                    }
                    if (m_library == nullptr)
                    {
                        return false;
                    }

                    if (!loadSymbol(m_init, "nvmlInit_v2") && !loadSymbol(m_init, "nvmlInit"))
                    {
                        shutdown();
                        return false;
                    }
                    loadSymbol(m_shutdownFn, "nvmlShutdown");
                    if (!loadSymbol(m_count, "nvmlDeviceGetCount_v2") && !loadSymbol(m_count, "nvmlDeviceGetCount"))
                    {
                        shutdown();
                        return false;
                    }
                    if (!loadSymbol(m_getHandle, "nvmlDeviceGetHandleByIndex_v2") && !loadSymbol(m_getHandle, "nvmlDeviceGetHandleByIndex"))
                    {
                        shutdown();
                        return false;
                    }
                    loadSymbol(m_getName, "nvmlDeviceGetName");
                    if (m_getName == nullptr)
                    {
                        loadSymbol(m_getName, "nvmlDeviceGetName_v2");
                    }
                    loadSymbol(m_getUtilization, "nvmlDeviceGetUtilizationRates");
                    loadSymbol(m_getMemory, "nvmlDeviceGetMemoryInfo");
                    loadSymbol(m_getTemperature, "nvmlDeviceGetTemperature");
                    loadSymbol(m_getPower, "nvmlDeviceGetPowerUsage");
                    loadSymbol(m_getPowerLimit, "nvmlDeviceGetEnforcedPowerLimit");
                    loadSymbol(m_getClock, "nvmlDeviceGetClockInfo");
                    loadSymbol(m_getPci, "nvmlDeviceGetPciInfo_v3");
                    loadSymbol(m_getDriver, "nvmlSystemGetDriverVersion");

                    if (m_init() != kNvmlSuccess)
                    {
                        shutdown();
                        return false;
                    }
                    m_initialized = true;
                    unsigned int count = 0;
                    if (m_count(&count) != kNvmlSuccess || count == 0)
                    {
                        shutdown();
                        return false;
                    }
                    return true;
                }

                void shutdown() noexcept override
                {
                    if (m_initialized && m_shutdownFn != nullptr)
                    {
                        m_shutdownFn();
                    }
                    m_initialized = false;
                    if (m_library != nullptr)
                    {
                        ::dlclose(m_library);
                        m_library = nullptr;
                    }
                    m_init = nullptr;
                    m_shutdownFn = nullptr;
                    m_count = nullptr;
                    m_getHandle = nullptr;
                    m_getName = nullptr;
                    m_getUtilization = nullptr;
                    m_getMemory = nullptr;
                    m_getTemperature = nullptr;
                    m_getPower = nullptr;
                    m_getPowerLimit = nullptr;
                    m_getClock = nullptr;
                    m_getPci = nullptr;
                    m_getDriver = nullptr;
                    m_slots.clear();
                }

                [[nodiscard]] std::vector<models::GpuInfo> collect() override
                {
                    std::vector<models::GpuInfo> devices;
                    if (!m_initialized || m_count == nullptr)
                    {
                        return devices;
                    }
                    unsigned int count = 0;
                    if (m_count(&count) != kNvmlSuccess)
                    {
                        return devices;
                    }
                    devices.reserve(count);
                    for (unsigned int index = 0; index < count; ++index)
                    {
                        // a laptop GPU that powered itself down must stay asleep
                        const auto known = m_slots.find(index);
                        if (known != m_slots.end() && !known->second.pciSlot.empty() && sysfs::readString("/sys/bus/pci/devices/" + known->second.pciSlot + "/power/runtime_status").value_or("") == "suspended")
                        {
                            models::GpuInfo info;
                            info.index = static_cast<int>(index);
                            info.provider = "NVML";
                            info.vendor = "NVIDIA";
                            info.name = known->second.name;
                            info.pciId = known->second.pciSlot;
                            info.sleeping = true;
                            devices.push_back(std::move(info));
                            continue;
                        }
                        NvmlDeviceT handle = nullptr;
                        if (m_getHandle(index, &handle) != kNvmlSuccess || handle == nullptr)
                        {
                            continue;
                        }
                        models::GpuInfo info;
                        info.index = static_cast<int>(index);
                        info.provider = "NVML";
                        info.vendor = "NVIDIA";
                        info.name = "NVIDIA GPU";
                        if (m_getName != nullptr)
                        {
                            char name[128]{};
                            if (m_getName(handle, name, sizeof(name)) == kNvmlSuccess && name[0] != '\0')
                            {
                                info.name = name;
                            }
                        }
                        if (NvmlPciInfo pci{}; m_getPci != nullptr && m_getPci(handle, &pci) == kNvmlSuccess)
                        {
                            // "00000000:01:00.0" -> "0000:01:00.0"
                            std::string slot(pci.busId, ::strnlen(pci.busId, sizeof(pci.busId)));
                            if (slot.size() > 12)
                            {
                                slot.erase(0, slot.size() - 12);
                            }
                            std::transform(slot.begin(), slot.end(), slot.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
                            info.pciId = slot;
                        }
                        m_slots[index] = Slot{info.pciId, info.name};
                        if (char version[96]{}; m_getDriver != nullptr && m_getDriver(version, sizeof(version)) == kNvmlSuccess)
                        {
                            info.driverVersion = version;
                        }
                        if (m_getUtilization != nullptr)
                        {
                            NvmlUtilization utilization{};
                            if (m_getUtilization(handle, &utilization) == kNvmlSuccess)
                            {
                                info.utilizationPercent = static_cast<double>(std::min(utilization.gpu, 100U));
                            }
                        }
                        if (m_getMemory != nullptr)
                        {
                            NvmlMemory memory{};
                            if (m_getMemory(handle, &memory) == kNvmlSuccess && memory.total > 0)
                            {
                                constexpr double mib = 1024.0 * 1024.0;
                                info.memoryTotalMb = static_cast<double>(memory.total) / mib;
                                info.memoryUsedMb = static_cast<double>(memory.used) / mib;
                            }
                        }
                        if (m_getTemperature != nullptr)
                        {
                            unsigned int temperature = 0;
                            if (m_getTemperature(handle, kNvmlTemperatureGpu, &temperature) == kNvmlSuccess)
                            {
                                info.temperatureC = static_cast<double>(temperature);
                            }
                        }
                        if (m_getPower != nullptr)
                        {
                            unsigned int milliwatts = 0;
                            if (m_getPower(handle, &milliwatts) == kNvmlSuccess)
                            {
                                info.powerW = static_cast<double>(milliwatts) / 1000.0;
                            }
                        }
                        if (m_getPowerLimit != nullptr)
                        {
                            unsigned int milliwatts = 0;
                            if (m_getPowerLimit(handle, &milliwatts) == kNvmlSuccess)
                            {
                                info.powerLimitW = static_cast<double>(milliwatts) / 1000.0;
                            }
                        }
                        if (m_getClock != nullptr)
                        {
                            unsigned int clock = 0;
                            if (m_getClock(handle, kNvmlClockGraphics, &clock) == kNvmlSuccess)
                            {
                                info.coreClockMhz = static_cast<double>(clock);
                            }
                            clock = 0;
                            if (m_getClock(handle, kNvmlClockMemory, &clock) == kNvmlSuccess)
                            {
                                info.memoryClockMhz = static_cast<double>(clock);
                            }
                        }
                        devices.push_back(std::move(info));
                    }
                    return devices;
                }

            private:
                template <typename Function>
                bool loadSymbol(Function& target, const char* symbol)
                {
                    target = reinterpret_cast<Function>(::dlsym(m_library, symbol));
                    return target != nullptr;
                }
                void* m_library{nullptr};
                bool m_initialized{false};
                NvmlReturnT (*m_init)() = nullptr;
                NvmlReturnT (*m_shutdownFn)() = nullptr;
                NvmlReturnT (*m_count)(unsigned int*) = nullptr;
                NvmlReturnT (*m_getHandle)(unsigned int, NvmlDeviceT*) = nullptr;
                NvmlReturnT (*m_getName)(NvmlDeviceT, char*, unsigned int) = nullptr;
                NvmlReturnT (*m_getUtilization)(NvmlDeviceT, NvmlUtilization*) = nullptr;
                NvmlReturnT (*m_getMemory)(NvmlDeviceT, NvmlMemory*) = nullptr;
                NvmlReturnT (*m_getTemperature)(NvmlDeviceT, int, unsigned int*) = nullptr;
                NvmlReturnT (*m_getPower)(NvmlDeviceT, unsigned int*) = nullptr;
                NvmlReturnT (*m_getPowerLimit)(NvmlDeviceT, unsigned int*) = nullptr;
                NvmlReturnT (*m_getClock)(NvmlDeviceT, int, unsigned int*) = nullptr;
                NvmlReturnT (*m_getPci)(NvmlDeviceT, NvmlPciInfo*) = nullptr;
                NvmlReturnT (*m_getDriver)(char*, unsigned int) = nullptr;

                struct Slot
                {
                    std::string pciSlot;
                    std::string name;
                };
                std::map<unsigned int, Slot> m_slots; // identity of the GPUs seen so far
        };
    }

    std::unique_ptr<GpuProvider> makeNvidiaProvider()
    {
        return std::make_unique<NvidiaProvider>();
    }
}
