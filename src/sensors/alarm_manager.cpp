#include "sensors/alarm_manager.hpp"
#include "utils/logger.hpp"
#include <iomanip>
#include <sstream>

namespace computer_center
{
    AlarmManager::AlarmManager(NotificationService* notifier): m_notifier(notifier) {}
    bool AlarmManager::shouldNotify(const std::string& key, std::chrono::steady_clock::time_point now)
    {
        auto it = m_states.find(key);
        if (it == m_states.end())
        {
            return true;
        }
        auto elapsed = std::chrono::duration_cast<std::chrono::seconds>(now - it->second.lastNotified).count();
        return elapsed >= m_cooldownSeconds;
    }

    void AlarmManager::evaluate(const std::shared_ptr<Sensor>& sensor)
    {
        if (!sensor || sensor->isFan())
        {
            return;
        }
        if (!m_enabled || !sensor->alarmEnabled() || !sensor->visible())
        {
            // if disabled, clear active state silently
            const std::lock_guard<std::mutex> guard(m_mu);
            m_states[sensor->id()].level = AlarmLevel::None;
            m_states[sensor->id()].active = false;
            return;
        }

        const auto st = sensor->status();
        if (st == SensorStatus::Unavailable)
        {
            return; // a missing reading is not a recovery
        }
        const double v = sensor->current();
        const std::string name = sensor->displayName();
        const std::string id = sensor->id();
        const auto now = std::chrono::steady_clock::now();
        AlarmLevel newLevel = AlarmLevel::None;
        if (st == SensorStatus::Critical)
        {
            newLevel = AlarmLevel::Critical;
        }
        else if (st == SensorStatus::Warning)
        {
            newLevel = AlarmLevel::Warning;
        }

        const std::lock_guard<std::mutex> lock(m_mu);
        auto& state = m_states[id];
        const AlarmLevel prev = state.level;

        if (newLevel == AlarmLevel::None)
        {
            if (state.active)
            {
                state.active = false;
                state.level = AlarmLevel::None;
                state.lastNotified = now;
                const AlarmEvent ev{id, name, AlarmLevel::None, v, true};
                m_events.push_back(ev);
                if (m_events.size() > 200)
                {
                    m_events.erase(m_events.begin());
                }
                Logger::instance().info("Alarm recovery: " + name + " = " + std::to_string(v) + " C");
                if (m_notifier)
                {
                    m_notifier->notify("Computer Center - Temperature recovered", name + " returned to normal (" + std::to_string(static_cast<int>(v)) + " °C)", "normal");
                }
            }
            return;
        }

        const bool escalate = (newLevel == AlarmLevel::Critical && prev != AlarmLevel::Critical);
        const bool newAlarm = (!state.active && newLevel != AlarmLevel::None);
        const bool remind = (state.active && shouldNotify(id, now) && newLevel == prev);
        if (newAlarm || escalate || remind)
        {
            state.active = true;
            state.level = newLevel;
            state.lastNotified = now;
            std::ostringstream ss;
            ss << name << " is " << (newLevel == AlarmLevel::Critical ? "CRITICAL" : "HIGH") << ": " << std::fixed << std::setprecision(1) << v << " °C";
            const std::string msg = ss.str();
            const AlarmEvent ev{id, name, newLevel, v, false};
            m_events.push_back(ev);
            if (m_events.size() > 200)
            {
                m_events.erase(m_events.begin());
            }
            if (newLevel == AlarmLevel::Critical)
            {
                Logger::instance().error("Alarm: " + msg);
            }
            else
            {
                Logger::instance().warn("Alarm: " + msg);
            }
            if (m_notifier)
            {
                const std::string title = (newLevel == AlarmLevel::Critical) ? "Computer Center - Critical temperature" : "Computer Center - High temperature";
                const std::string urgency = (newLevel == AlarmLevel::Critical) ? "critical" : "normal";
                m_notifier->notify(title, msg, urgency);
            }
        }
        else
        {
            state.level = newLevel;
            state.active = true;
        }
    }

    AlarmLevel AlarmManager::levelFor(const std::string& sensorId) const
    {
        const std::lock_guard<std::mutex> lock(m_mu);
        auto it = m_states.find(sensorId);
        if (it == m_states.end())
        {
            return AlarmLevel::None;
        }
        return it->second.level;
    }

    std::vector<AlarmManager::AlarmEvent> AlarmManager::recentEvents(size_t max) const
    {
        const std::lock_guard<std::mutex> lock(m_mu);
        if (m_events.size() <= max)
        {
            return m_events;
        }
        return std::vector<AlarmEvent>(m_events.end() - static_cast<long>(max), m_events.end());
    }
}
