#include "collectors/gpu/gpu_manager.hpp"
#include "utils/logger.hpp"
#include <exception>
#include <string>
#include <utility>

namespace computer_center::collectors::gpu
{
    GpuManager::~GpuManager()
    {
        shutdown();
    }

    void GpuManager::initialize()
    {
        if (m_initialized)
        {
            return;
        }
        m_initialized = true;
        m_status.clear();
        m_providers.clear();
        m_providers.push_back(makeNvidiaProvider());
        m_providers.push_back(makeAmdProvider());
        m_providers.push_back(makeIntelProvider());

        std::vector<std::unique_ptr<GpuProvider>> active;
        for (auto& provider : m_providers)
        {
            const std::string label = std::string(provider->vendor()) + " " + std::string(provider->name());
            try
            {
                if (provider->initialize())
                {
                    m_status.push_back(label + ": ready");
                    active.push_back(std::move(provider));
                }
                else
                {
                    m_status.push_back(label + ": unavailable");
                }
            }
            catch (const std::exception& error)
            {
                m_status.push_back(label + ": error: " + error.what());
                utils::logWarn("GPU provider " + label + " failed: " + error.what());
            }
            catch (...)
            {
                m_status.push_back(label + ": unknown error");
                utils::logWarn("GPU provider " + label + " failed");
            }
        }
        m_providers = std::move(active);
    }

    models::GpuSnapshot GpuManager::collect(int preferredDevice)
    {
        (void)preferredDevice;
        models::GpuSnapshot snapshot;
        snapshot.providerStatus = m_status;
        snapshot.enabled = m_initialized;
        if (!m_initialized)
        {
            return snapshot;
        }

        int globalIndex = 0;
        for (auto& provider : m_providers)
        {
            try
            {
                auto devices = provider->collect();
                for (auto& device : devices)
                {
                    device.index = globalIndex++;
                    if (device.provider.empty())
                    {
                        device.provider = std::string(provider->name());
                    }
                    if (device.vendor.empty())
                    {
                        device.vendor = std::string(provider->vendor());
                    }
                    snapshot.devices.push_back(std::move(device));
                }
            }
            catch (const std::exception& error)
            {
                utils::logWarn(std::string("GPU provider ") + std::string(provider->name()) + " collect failed: " + error.what());
            }
            catch (...)
            {
                utils::logWarn("GPU provider collect failed");
            }
        }
        snapshot.available = !snapshot.devices.empty();
        return snapshot;
    }

    void GpuManager::shutdown() noexcept
    {
        for (auto& provider : m_providers)
        {
            try
            {
                provider->shutdown();
            }
            catch (...)
            {
                utils::logWarn("GPU provider shutdown failed");
            }
        }
        m_providers.clear();
        m_initialized = false;
    }

    bool GpuManager::initialized() const noexcept
    {
        return m_initialized;
    }
}
