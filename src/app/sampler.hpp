#pragma once

#include "app/state.hpp"
#include <condition_variable>
#include <functional>
#include <mutex>
#include <thread>

namespace computer_center
{
    struct SamplerConfig
    {
        int intervalMs{1000};
        bool paused{false};
        bool processes{true}; // the process list is only needed while the window is visible
    };

    // reads the system metrics on its own thread and publishes immutable snapshots
    class Sampler
    {
        public:
            Sampler(AppState& state, std::function<void()> onUpdate);
            ~Sampler();
            Sampler(const Sampler&) = delete;
            Sampler& operator=(const Sampler&) = delete;
            void start();
            void stop();
            void configure(const SamplerConfig& config);

        private:
            void run();
            void record(const SystemSnapshot& snapshot, bool freshDisk, bool freshNetwork);
            std::mutex m_mutex;
            std::condition_variable m_wake;
            SamplerConfig m_config;
            AppState& m_state;
            std::function<void()> m_onUpdate;
            std::thread m_worker;
            bool m_stop{false};
            bool m_configChanged{false};
    };
}
