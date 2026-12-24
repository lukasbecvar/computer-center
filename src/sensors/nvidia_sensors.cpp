#include "collectors/gpu/provider.hpp"
#include "sensors/sensor_source.hpp"
#include <chrono>
#include <memory>

namespace computer_center
{
    namespace
    {
        // one NVML query serves all GPUs of a polling round
        class NvidiaReader
        {
            public:
                NvidiaReader(): m_provider(collectors::gpu::makeNvidiaProvider()), m_ready(m_provider->initialize()) {}
                [[nodiscard]] const std::vector<models::GpuInfo>& devices()
                {
                    const auto now = std::chrono::steady_clock::now();
                    if (m_ready && (!m_loaded || now - m_last > std::chrono::milliseconds(200)))
                    {
                        m_devices = m_provider->collect();
                        m_last = now;
                        m_loaded = true;
                    }
                    return m_devices;
                }

            private:
                std::unique_ptr<collectors::gpu::GpuProvider> m_provider;
                std::vector<models::GpuInfo> m_devices;
                std::chrono::steady_clock::time_point m_last{};
                bool m_ready = false;
                bool m_loaded = false;
        };
    }

    SensorSource makeNvidiaSensorSource()
    {
        auto reader = std::make_shared<NvidiaReader>();
        return [reader]
        {
            std::vector<DiscoveredSensor> result;
            for (const auto& gpu : reader->devices())
            {
                DiscoveredSensor sensor;
                sensor.id = "nvml:" + (gpu.pciId.empty() ? "gpu" + std::to_string(gpu.index) : gpu.pciId);
                sensor.name = gpu.name;
                sensor.category = SensorCategory::GPU;
                sensor.source = "NVML";
                sensor.read = [reader, index = gpu.index]() -> std::optional<double>
                {
                    for (const auto& device : reader->devices())
                    {
                        if (device.index == index)
                        {
                            return device.temperatureC;
                        }
                    }
                    return std::nullopt;
                };
                result.push_back(std::move(sensor));
            }
            return result;
        };
    }
}
