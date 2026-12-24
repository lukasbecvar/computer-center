#include "collectors/gpu/provider.hpp"
#include "collectors/gpu/sysfs_gpu.hpp"
#include "utils/fs.hpp"
#include <algorithm>
#include <memory>
#include <string>
#include <vector>

namespace computer_center::collectors::gpu
{
    namespace
    {
        class AmdProvider final : public GpuProvider
        {
            public:
                [[nodiscard]] std::string_view name() const noexcept override { return "sysfs"; }
                [[nodiscard]] std::string_view vendor() const noexcept override { return "AMD"; }
                [[nodiscard]] bool initialize() override { return !filteredCards().empty(); }
                void shutdown() noexcept override {}
                [[nodiscard]] std::vector<models::GpuInfo> collect() override
                {
                    std::vector<models::GpuInfo> devices;
                    const auto cards = filteredCards();
                    devices.reserve(cards.size());
                    int index = 0;
                    for (const auto& card : cards)
                    {
                        models::GpuInfo info;
                        info.index = index++;
                        info.provider = "sysfs";
                        info.vendor = "AMD";
                        info.pciId = card.pciId;
                        info.name = sysfs::readString(card.devicePath + "/product_name").value_or(sysfs::cardLabel(card, "AMD Radeon GPU"));

                        if (auto busy = sysfs::readGpuBusyPercent(card.devicePath); busy.has_value())
                        {
                            info.utilizationPercent = std::clamp(*busy, 0.0, 100.0);
                        }
                        constexpr double mib = 1024.0 * 1024.0;
                        if (auto total = sysfs::readDouble(card.devicePath + "/mem_info_vram_total"); total.has_value() && *total > 0.0)
                        {
                            info.memoryTotalMb = *total / mib;
                        }
                        if (auto used = sysfs::readDouble(card.devicePath + "/mem_info_vram_used"); used.has_value())
                        {
                            info.memoryUsedMb = *used / mib;
                        }
                        info.temperatureC = sysfs::readTemperatureC(card.devicePath);
                        info.powerW = sysfs::readPowerW(card.devicePath);
                        info.powerLimitW = sysfs::readHwmonScaled(card.devicePath, {"power1_cap", "power1_max"}, 1'000'000.0);
                        info.coreClockMhz = sysfs::readActiveDpmClockMhz(card.devicePath + "/pp_dpm_sclk");
                        info.memoryClockMhz = sysfs::readActiveDpmClockMhz(card.devicePath + "/pp_dpm_mclk");
                        if (info.name.empty())
                        {
                            info.name = "AMD GPU";
                        }
                        devices.push_back(std::move(info));
                    }
                    return devices;
                }

            private:
                [[nodiscard]] static std::vector<sysfs::DrmCard> filteredCards()
                {
                    std::vector<sysfs::DrmCard> result;
                    for (auto& card : sysfs::scanDrmCards())
                    {
                        const std::string vendor = card.vendorId;
                        if (vendor == "0x1002" || vendor == "0x10005")
                        {
                            result.push_back(std::move(card));
                        }
                    }
                    return result;
                }
        };
    }

    std::unique_ptr<GpuProvider> makeAmdProvider()
    {
        return std::make_unique<AmdProvider>();
    }
}
