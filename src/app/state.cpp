#include "app/state.hpp"
#include <utility>

namespace computer_center
{
    SystemState::SystemState()
    {
        auto snapshot = std::make_shared<SystemSnapshot>();
        snapshot->cpu = std::make_shared<const models::CpuSnapshot>();
        snapshot->memory = std::make_shared<const models::MemorySnapshot>();
        snapshot->network = std::make_shared<const models::NetworkSnapshot>();
        snapshot->disk = std::make_shared<const models::DiskSnapshot>();
        snapshot->processes = std::make_shared<const models::ProcessSnapshot>();
        snapshot->gpu = std::make_shared<const models::GpuSnapshot>();
        m_snapshot = std::move(snapshot);
    }

    void SystemState::publish(std::shared_ptr<const SystemSnapshot> snapshot)
    {
        const std::lock_guard<std::mutex> lock(m_mutex);
        m_snapshot = std::move(snapshot);
    }

    std::shared_ptr<const SystemSnapshot> SystemState::latest() const
    {
        const std::lock_guard<std::mutex> lock(m_mutex);
        return m_snapshot;
    }
}
