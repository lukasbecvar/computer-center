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
        class IntelProvider final : public GpuProvider
        {
            public:
                [[nodiscard]] std::string_view name() const noexcept override { return "sysfs"; }
                [[nodiscard]] std::string_view vendor() const noexcept override { return "Intel"; }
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
                        info.vendor = "Intel";
                        info.pciId = card.pciId;
                        info.name = sysfs::readString(card.devicePath + "/product_name").value_or(sysfs::cardLabel(card, "Intel Graphics"));

                        if (auto busy = sysfs::readGpuBusyPercent(card.devicePath); busy.has_value())
                        {
                            info.utilizationPercent = std::clamp(*busy, 0.0, 100.0);
                        }
                        info.temperatureC = sysfs::readTemperatureC(card.devicePath);
                        info.powerW = sysfs::readPowerW(card.devicePath);

                        const std::vector<std::string> clockPaths =
                        {
                            card.devicePath + "/tile0/gt0/freq0/cur_freq",
                            card.devicePath + "/gt/gt0/rps_cur_freq_mhz",
                            card.devicePath + "/gt_cur_freq_mhz",
                            card.cardPath + "/gt/gt0/rps_cur_freq_mhz",
                            card.cardPath + "/gt_cur_freq_mhz",
                        };
                        for (const auto& path : clockPaths)
                        {
                            if (auto clock = sysfs::readClockMhz(path); clock.has_value())
                            {
                                info.coreClockMhz = clock;
                                break;
                            }
                        }
                        if (info.name.empty())
                        {
                            info.name = "Intel GPU";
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
                        if (vendor == "0x8086")
                        {
                            result.push_back(std::move(card));
                        }
                    }
                    return result;
                }
        };
    }

    std::unique_ptr<GpuProvider> makeIntelProvider()
    {
        return std::make_unique<IntelProvider>();
    }
}
