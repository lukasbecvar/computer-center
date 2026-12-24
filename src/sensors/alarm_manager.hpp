#pragma once
#include "platform/notifications.hpp"
#include "sensors/sensor.hpp"
#include <atomic>
#include <chrono>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace computer_center
{
    enum class AlarmLevel
    {
        None,
        Warning,
        Critical
    };

    struct AlarmState
    {
        AlarmLevel level = AlarmLevel::None;
        std::chrono::steady_clock::time_point lastNotified{};
        bool active = false;
    };

    class AlarmManager
    {
        public:
            explicit AlarmManager(NotificationService* notifier = nullptr);
            void setNotifier(NotificationService* n) { m_notifier = n; }
            void setCooldownSeconds(int seconds) { m_cooldownSeconds = seconds; }
            int cooldownSeconds() const { return m_cooldownSeconds; }
            void setEnabled(bool e) { m_enabled = e; }
            bool enabled() const { return m_enabled; }
            void evaluate(const std::shared_ptr<Sensor>& sensor);
            AlarmLevel levelFor(const std::string& sensorId) const;
            struct AlarmEvent
            {
                std::string sensorId;
                std::string sensorName;
                AlarmLevel level = AlarmLevel::None;
                double value = 0.0;
                bool recovery = false;
            };
            std::vector<AlarmEvent> recentEvents(size_t max = 50) const;

        private:
            bool shouldNotify(const std::string& key, std::chrono::steady_clock::time_point now);
            NotificationService* m_notifier = nullptr;
            mutable std::mutex m_mu;
            std::map<std::string, AlarmState> m_states;
            std::vector<AlarmEvent> m_events;
            std::atomic<int> m_cooldownSeconds{60};
            std::atomic<bool> m_enabled{true};
    };
}
