#include "sensors/sensor.hpp"
#include <limits>
#include <utility>

namespace computer_center
{
    Sensor::Sensor(std::string id, std::string name, SensorCategory category, std::string source): m_id(std::move(id)), m_name(std::move(name)), m_category(category), m_source(std::move(source)) {}

    std::string Sensor::name() const
    {
        const std::lock_guard<std::mutex> lock(m_mu);
        return m_name;
    }

    void Sensor::setName(std::string n)
    {
        const std::lock_guard<std::mutex> lock(m_mu);
        m_name = std::move(n);
    }

    void Sensor::setDisplayName(std::string n)
    {
        const std::lock_guard<std::mutex> lock(m_mu);
        m_displayName = std::move(n);
    }

    std::string Sensor::displayName() const
    {
        const std::lock_guard<std::mutex> lock(m_mu);
        return m_displayName.empty() ? m_name : m_displayName;
    }

    void Sensor::update(double value, bool valid)
    {
        const std::lock_guard<std::mutex> lock(m_mu);
        m_lastUpdate = std::chrono::steady_clock::now();
        if (!valid)
        {
            m_available = false;
            return;
        }
        m_current = value;
        m_available = true;
        if (!m_hasValue)
        {
            m_min = value;
            m_max = value;
            m_hasValue = true;
        }
        else
        {
            if (value < m_min)
            {
                m_min = value;
            }
            if (value > m_max)
            {
                m_max = value;
            }
        }
    }

    SensorReading Sensor::reading() const
    {
        const std::lock_guard<std::mutex> lock(m_mu);
        return SensorReading{m_current, m_available, m_lastUpdate};
    }

    double Sensor::current() const
    {
        const std::lock_guard<std::mutex> lock(m_mu);
        return m_current;
    }

    double Sensor::minValue() const
    {
        const std::lock_guard<std::mutex> lock(m_mu);
        return m_hasValue ? m_min : 0.0;
    }

    double Sensor::maxValue() const
    {
        const std::lock_guard<std::mutex> lock(m_mu);
        return m_hasValue ? m_max : 0.0;
    }

    bool Sensor::hasValue() const
    {
        const std::lock_guard<std::mutex> lock(m_mu);
        return m_hasValue;
    }

    bool Sensor::available() const
    {
        const std::lock_guard<std::mutex> lock(m_mu);
        return m_available;
    }

    std::chrono::steady_clock::time_point Sensor::lastUpdate() const
    {
        const std::lock_guard<std::mutex> lock(m_mu);
        return m_lastUpdate;
    }

    void Sensor::resetMinMax()
    {
        const std::lock_guard<std::mutex> lock(m_mu);
        if (m_hasValue && m_available)
        {
            m_min = m_current;
            m_max = m_current;
        }
        else
        {
            m_hasValue = false;
            m_min = 0.0;
            m_max = 0.0;
        }
    }

    SensorStatus Sensor::status() const
    {
        const std::lock_guard<std::mutex> lock(m_mu);
        if (!m_available || !m_hasValue)
        {
            return SensorStatus::Unavailable;
        }
        const auto crit = m_critOverride.has_value() ? m_critOverride : m_crit;
        const auto warn = m_warnOverride.has_value() ? m_warnOverride : m_warn;
        if (crit.has_value() && m_current >= *crit)
        {
            return SensorStatus::Critical;
        }
        if (warn.has_value() && m_current >= *warn)
        {
            return SensorStatus::Warning;
        }
        return SensorStatus::Normal;
    }

    void Sensor::setThresholds(std::optional<double> warn, std::optional<double> crit)
    {
        const std::lock_guard<std::mutex> lock(m_mu);
        m_warn = warn;
        m_crit = crit;
    }

    std::optional<double> Sensor::warningThreshold() const
    {
        const std::lock_guard<std::mutex> lock(m_mu);
        return m_warnOverride.has_value() ? m_warnOverride : m_warn;
    }

    std::optional<double> Sensor::criticalThreshold() const
    {
        const std::lock_guard<std::mutex> lock(m_mu);
        return m_critOverride.has_value() ? m_critOverride : m_crit;
    }

    void Sensor::setVisible(bool v)
    {
        const std::lock_guard<std::mutex> lock(m_mu); m_visible = v;
    }

    bool Sensor::visible() const
    {
        const std::lock_guard<std::mutex> lock(m_mu); return m_visible;
    }

    void Sensor::setAlarmEnabled(bool v)
    {
        const std::lock_guard<std::mutex> lock(m_mu); m_alarmEnabled = v;
    }

    bool Sensor::alarmEnabled() const
    {
        const std::lock_guard<std::mutex> lock(m_mu); return m_alarmEnabled;
    }

    SensorConfig Sensor::config() const
    {
        const std::lock_guard<std::mutex> lock(m_mu);
        SensorConfig c;
        c.visible = m_visible;
        c.displayName = m_displayName;
        c.warningThreshold = m_warnOverride;
        c.criticalThreshold = m_critOverride;
        c.alarmEnabled = m_alarmEnabled;
        return c;
    }

    void Sensor::applyConfig(const SensorConfig& cfg)
    {
        const std::lock_guard<std::mutex> lock(m_mu);
        m_visible = cfg.visible;
        m_displayName = cfg.displayName;
        m_warnOverride = cfg.warningThreshold;
        m_critOverride = cfg.criticalThreshold;
        m_alarmEnabled = cfg.alarmEnabled;
    }

    const char* Sensor::categoryName(SensorCategory c)
    {
        switch (c)
        {
            case SensorCategory::CPU: return "CPU";
            case SensorCategory::GPU: return "GPU";
            case SensorCategory::Storage: return "Storage";
            case SensorCategory::Motherboard: return "Motherboard";
            case SensorCategory::Other: return "Other";
            case SensorCategory::Fan: return "Fan";
        }
        return "Other";
    }

    const char* Sensor::statusName(SensorStatus s)
    {
        switch (s)
        {
            case SensorStatus::Normal: return "Normal";
            case SensorStatus::Warning: return "Warning";
            case SensorStatus::Critical: return "Critical";
            case SensorStatus::Unavailable: return "Unavailable";
        }
        return "Unavailable";
    }
}
