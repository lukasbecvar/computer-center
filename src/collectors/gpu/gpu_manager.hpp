#pragma once

#include "collectors/gpu/provider.hpp"
#include "models/gpu.hpp"
#include <memory>
#include <string>
#include <vector>

namespace computer_center::collectors::gpu
{
    class GpuManager
    {
        public:
            GpuManager() = default;
            ~GpuManager();
            GpuManager(const GpuManager&) = delete;
            GpuManager& operator=(const GpuManager&) = delete;
            void initialize();
            [[nodiscard]] models::GpuSnapshot collect(int preferredDevice);
            void shutdown() noexcept;
            [[nodiscard]] bool initialized() const noexcept;

        private:
            std::vector<std::unique_ptr<GpuProvider>> m_providers;
            std::vector<std::string> m_status;
            bool m_initialized{false};
    };
}
