#include "app/sampler.hpp"
#include "collectors/cpu.hpp"
#include "collectors/disk.hpp"
#include "collectors/gpu/gpu_manager.hpp"
#include "collectors/memory.hpp"
#include "collectors/network.hpp"
#include "collectors/processes.hpp"
#include "utils/logger.hpp"
#include "utils/system_info.hpp"
#include <chrono>
#include <exception>
#include <memory>
#include <string>
#include <utility>

namespace computer_center
{
    namespace
    {
        constexpr auto kProcessInterval = std::chrono::milliseconds(2000);
    }

    Sampler::Sampler(AppState& state, std::function<void()> onUpdate): m_state(state), m_onUpdate(std::move(onUpdate)) {}

    Sampler::~Sampler()
    {
        stop();
    }

    void Sampler::start()
    {
        if (!m_worker.joinable())
        {
            m_stop = false;
            m_worker = std::thread([this] { run(); });
        }
    }

    void Sampler::stop()
    {
        {
            const std::lock_guard<std::mutex> lock(m_mutex);
            m_stop = true;
        }
        m_wake.notify_all();
        if (m_worker.joinable())
        {
            m_worker.join();
        }
    }

    void Sampler::configure(const SamplerConfig& config)
    {
        {
            const std::lock_guard<std::mutex> lock(m_mutex);
            m_config = config;
            m_configChanged = true;
        }
        m_wake.notify_all();
    }

    void Sampler::record(const SystemSnapshot& snapshot, bool freshDisk, bool freshNetwork)
    {
        auto& history = m_state.history;
        const auto& cpu = *snapshot.cpu;
        if (cpu.usage.valid)
        {
            history.push("cpu.total", cpu.usage.total);
            history.push("cpu.user", cpu.usage.user + cpu.usage.nice);
            history.push("cpu.system", cpu.usage.system + cpu.usage.irq + cpu.usage.softirq);
            history.push("cpu.iowait", cpu.usage.iowait);
            history.push("cpu.steal", cpu.usage.steal);
        }
        if (cpu.averageFrequencyMhz > 0.0)
        {
            history.push("cpu.frequency", cpu.averageFrequencyMhz);
        }
        if (cpu.pressure.available)
        {
            history.push("cpu.pressure", cpu.pressure.someAvg10);
        }
        if (snapshot.memory->available)
        {
            history.push("memory.used", snapshot.memory->usedPercent);
            history.push("memory.swap", snapshot.memory->swapUsedPercent);
            if (snapshot.memory->pressure.available)
            {
                history.push("memory.pressure", snapshot.memory->pressure.someAvg10);
            }
        }
        for (const auto& gpu : snapshot.gpu->devices)
        {
            const std::string key = "gpu" + std::to_string(gpu.index);
            if (gpu.utilizationPercent.has_value() || gpu.sleeping)
            {
                history.push(key + ".utilization", gpu.utilizationPercent.value_or(0.0));
            }
            if (gpu.memoryUsedMb.has_value() && gpu.memoryTotalMb.value_or(0.0) > 0.0)
            {
                history.push(key + ".memory", *gpu.memoryUsedMb / *gpu.memoryTotalMb * 100.0);
            }
            if (gpu.temperatureC.has_value())
            {
                history.push(key + ".temperature", *gpu.temperatureC);
            }
            if (gpu.powerW.has_value())
            {
                history.push(key + ".power", *gpu.powerW);
            }
        }
        // rates need two samples
        if (freshNetwork && snapshot.network->elapsedSeconds > 0.0)
        {
            double rx = 0.0;
            double tx = 0.0;
            for (const auto& interface : snapshot.network->interfaces)
            {
                if (!interface.loopback && !interface.virtualDevice)
                {
                    rx += interface.rxRate;
                    tx += interface.txRate;
                }
                // containers create an interface with a new random name at every start, do not collect those
                if (!interface.loopback && !interface.name.starts_with("veth"))
                {
                    history.push("network." + interface.name + ".rx", interface.rxRate);
                    history.push("network." + interface.name + ".tx", interface.txRate);
                }
            }
            history.push("network.rx", rx);
            history.push("network.tx", tx);
        }
        if (freshDisk && snapshot.disk->elapsedSeconds > 0.0)
        {
            double read = 0.0;
            double write = 0.0;
            for (const auto& disk : snapshot.disk->devices)
            {
                read += disk.readRate;
                write += disk.writeRate;
                history.push("disk." + disk.name + ".read", disk.readRate);
                history.push("disk." + disk.name + ".write", disk.writeRate);
            }
            history.push("disk.read", read);
            history.push("disk.write", write);
        }
    }

    void Sampler::run()
    {
        collectors::CpuCollector cpuCollector;
        const collectors::MemoryCollector memoryCollector;
        collectors::NetworkCollector networkCollector;
        collectors::DiskCollector diskCollector;
        collectors::ProcessCollector processCollector;
        collectors::gpu::GpuManager gpuManager;
        gpuManager.initialize();
        std::string lastLoggedError;
        std::chrono::steady_clock::time_point lastProcesses{};

        std::unique_lock<std::mutex> lock(m_mutex);
        while (!m_stop)
        {
            const SamplerConfig config = m_config;
            m_configChanged = false;
            if (config.paused)
            {
                m_wake.wait(lock, [this] { return m_stop || m_configChanged; });
                continue;
            }
            lock.unlock();

            const auto started = std::chrono::steady_clock::now();
            auto snapshot = std::make_shared<SystemSnapshot>(*m_state.system.latest());
            ++snapshot->sequence;
            snapshot->errors.clear();
            // one failing collector must not take the others down
            const auto guarded = [&snapshot](const char* name, const auto& action)
            {
                try
                {
                    if (!action())
                    {
                        snapshot->errors.push_back(std::string(name) + " statistics unavailable");
                        return false;
                    }
                    return true;
                }
                catch (const std::exception& error)
                {
                    snapshot->errors.push_back(std::string(name) + " collector: " + error.what());
                    return false;
                }
            };
            const auto publish = [](auto& slot, auto value)
            {
                using Value = decltype(value);
                if (!value.available)
                {
                    return false;
                }
                slot = std::make_shared<const Value>(std::move(value));
                return true;
            };
            guarded("CPU", [&] { return publish(snapshot->cpu, cpuCollector.collect()); });
            guarded("memory", [&] { return publish(snapshot->memory, memoryCollector.collect()); });
            const bool freshNetwork = guarded("network", [&] { return publish(snapshot->network, networkCollector.collect({})); });
            const bool freshDisk = guarded("disk", [&] { return publish(snapshot->disk, diskCollector.collect({})); });
            guarded("GPU", [&]
            {
                snapshot->gpu = std::make_shared<const models::GpuSnapshot>(gpuManager.collect(0)); // no GPU is fine
                return true;
            });
            if (config.processes && started - lastProcesses >= kProcessInterval - std::chrono::milliseconds(100))
            {
                guarded("process", [&]
                {
                    auto processes = processCollector.collect({});
                    if (!processes->available)
                    {
                        return false;
                    }
                    snapshot->processes = std::move(processes);
                    return true;
                });
                lastProcesses = started;
            }
            snapshot->uptimeSeconds = utils::readUptimeSeconds();
            snapshot->sampleDurationMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - started).count();

            std::string summary;
            for (const auto& error : snapshot->errors)
            {
                summary += (summary.empty() ? "" : "; ") + error;
            }
            if (!summary.empty() && summary != lastLoggedError)
            {
                utils::logWarn("sampling: " + summary);
            }
            lastLoggedError = summary;

            record(*snapshot, freshDisk, freshNetwork);
            m_state.system.publish(std::move(snapshot));
            m_onUpdate();

            lock.lock();
            // subtract the time spent sampling, so that the interval stays exact
            m_wake.wait_until(lock, started + std::chrono::milliseconds(config.intervalMs), [this] { return m_stop || m_configChanged; });
        }
    }
}
