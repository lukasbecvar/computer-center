#pragma once

#include "app/history_store.hpp"
#include "models/cpu.hpp"
#include "models/disk.hpp"
#include "models/gpu.hpp"
#include "models/memory.hpp"
#include "models/network.hpp"
#include "models/process.hpp"
#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace computer_center
{
    // immutable once published; the parts are never null
    struct SystemSnapshot
    {
        std::shared_ptr<const models::CpuSnapshot> cpu;
        std::shared_ptr<const models::MemorySnapshot> memory;
        std::shared_ptr<const models::NetworkSnapshot> network;
        std::shared_ptr<const models::DiskSnapshot> disk;
        std::shared_ptr<const models::ProcessSnapshot> processes;
        std::shared_ptr<const models::GpuSnapshot> gpu;
        std::uint64_t sequence{0};
        double sampleDurationMs{0.0};
        double uptimeSeconds{0.0};
        std::vector<std::string> errors;
    };

    class SystemState
    {
        public:
            SystemState();
            void publish(std::shared_ptr<const SystemSnapshot> snapshot);
            [[nodiscard]] std::shared_ptr<const SystemSnapshot> latest() const;

        private:
            mutable std::mutex m_mutex;
            std::shared_ptr<const SystemSnapshot> m_snapshot;
    };

    // everything the background threads hand over to the user interface
    struct AppState
    {
        SystemState system;
        HistoryStore history;
    };
}
