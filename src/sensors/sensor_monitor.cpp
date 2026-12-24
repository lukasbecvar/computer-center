#include "sensors/sensor_monitor.hpp"
#include "utils/logger.hpp"
#include <chrono>
#include <exception>
#include <utility>

namespace computer_center
{
    SensorMonitor::SensorMonitor(SensorManager& manager, HistoryStore& history, AlarmManager& alarms, std::function<void()> onUpdate): m_manager(manager), m_history(history), m_alarms(alarms), m_onUpdate(std::move(onUpdate)) {}

    SensorMonitor::~SensorMonitor()
    {
        stop();
    }

    void SensorMonitor::start()
    {
        if (!m_worker.joinable())
        {
            m_stop = false;
            m_worker = std::thread([this] { run(); });
        }
    }

    void SensorMonitor::stop()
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

    void SensorMonitor::setIntervalMs(int milliseconds)
    {
        {
            const std::lock_guard<std::mutex> lock(m_mutex);
            m_intervalMs = milliseconds;
            m_changed = true;
        }
        m_wake.notify_all();
    }

    void SensorMonitor::setPaused(bool paused)
    {
        {
            const std::lock_guard<std::mutex> lock(m_mutex);
            m_paused = paused;
            m_changed = true;
        }
        m_wake.notify_all();
    }

    void SensorMonitor::requestRediscovery()
    {
        {
            const std::lock_guard<std::mutex> lock(m_mutex);
            m_rediscover = true;
            m_changed = true;
        }
        m_wake.notify_all();
    }

    void SensorMonitor::pollOnce()
    {
        m_manager.poll();
        for (const auto& sensor : m_manager.all())
        {
            if (sensor->available())
            {
                m_history.push(historyKey(sensor->id()), sensor->current());
            }
            m_alarms.evaluate(sensor);
        }
    }

    void SensorMonitor::run()
    {
        std::unique_lock<std::mutex> lock(m_mutex);
        while (!m_stop)
        {
            const bool rediscover = std::exchange(m_rediscover, false);
            const bool poll = !m_paused || rediscover;
            m_changed = false;
            lock.unlock();
            try
            {
                if (rediscover)
                {
                    m_manager.discover();
                }
                if (poll)
                {
                    pollOnce();
                    m_onUpdate();
                }
            }
            catch (const std::exception& error)
            {
                utils::logError(std::string("sensor monitor: ") + error.what());
            }
            lock.lock();
            m_wake.wait_for(lock, std::chrono::milliseconds(m_intervalMs), [this] { return m_stop || m_changed; });
        }
    }
}
