#pragma once

#include "app/history_store.hpp"
#include "sensors/alarm_manager.hpp"
#include "sensors/sensor_manager.hpp"
#include <atomic>
#include <condition_variable>
#include <functional>
#include <mutex>
#include <thread>

namespace computer_center
{
    // polls the temperature sensors on its own thread
    class SensorMonitor
    {
        public:
            SensorMonitor(SensorManager& manager, HistoryStore& history, AlarmManager& alarms, std::function<void()> onUpdate);
            ~SensorMonitor();
            SensorMonitor(const SensorMonitor&) = delete;
            SensorMonitor& operator=(const SensorMonitor&) = delete;
            void start();
            void stop();
            void setIntervalMs(int milliseconds);
            void setPaused(bool paused);
            // looks for new sensors on the monitor thread, the caller does not wait
            void requestRediscovery();
            [[nodiscard]] static std::string historyKey(const std::string& sensorId) { return "sensor:" + sensorId; }

        private:
            void run();
            void pollOnce();
            SensorManager& m_manager;
            HistoryStore& m_history;
            AlarmManager& m_alarms;
            std::function<void()> m_onUpdate;
            std::mutex m_mutex;
            std::condition_variable m_wake;
            std::thread m_worker;
            int m_intervalMs = 2000;
            bool m_stop = false;
            bool m_paused = false;
            bool m_rediscover = true;
            bool m_changed = false;
    };
}
