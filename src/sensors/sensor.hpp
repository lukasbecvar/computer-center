#pragma once
#include <atomic>
#include <chrono>
#include <cstdint>
#include <mutex>
#include <optional>
#include <string>

namespace computer_center
{
    enum class SensorCategory
    {
        CPU,
        GPU,
        Storage,
        Motherboard,
        Other,
        Fan // the only category measured in RPM, without limits and alarms
    };

    enum class SensorStatus
    {
        Normal,
        Warning,
        Critical,
        Unavailable
    };

    struct SensorReading
    {
        double value = 0.0;
        bool valid = false;
        std::chrono::steady_clock::time_point timestamp{};
    };

    struct SensorConfig
    {
        bool visible = true;
        std::string displayName; // empty = default name
        std::optional<double> warningThreshold; // overrides the global limits
        std::optional<double> criticalThreshold;
        bool alarmEnabled = true;
        [[nodiscard]] bool operator==(const SensorConfig&) const = default;
    };

    class Sensor
    {
        public:
            Sensor(std::string id, std::string name, SensorCategory category, std::string source);
            const std::string& id() const { return m_id; }
            std::string name() const;
            void setName(std::string n); // default name, e.g. after a rediscovery
            const std::string& source() const { return m_source; }
            SensorCategory category() const { return m_category; }
            bool isFan() const { return m_category == SensorCategory::Fan; }
            void setDisplayName(std::string n);
            std::string displayName() const;
            void update(double value, bool valid);
            SensorReading reading() const;
            double current() const;
            double minValue() const;
            double maxValue() const;
            bool hasValue() const;
            bool available() const;
            std::chrono::steady_clock::time_point lastUpdate() const;
            void resetMinMax();
            SensorStatus status() const;
            void setThresholds(std::optional<double> warn, std::optional<double> crit);
            std::optional<double> warningThreshold() const;
            std::optional<double> criticalThreshold() const;
            void setVisible(bool v);
            bool visible() const;
            void setAlarmEnabled(bool v);
            bool alarmEnabled() const;
            SensorConfig config() const;
            void applyConfig(const SensorConfig& cfg);
            static const char* categoryName(SensorCategory c);
            static const char* statusName(SensorStatus s);

        private:
            std::string m_id;
            std::string m_name;
            std::string m_displayName;
            SensorCategory m_category;
            std::string m_source;
            mutable std::mutex m_mu;
            double m_current = 0.0;
            double m_min = 0.0;
            double m_max = 0.0;
            bool m_hasValue = false;
            bool m_available = false;
            std::chrono::steady_clock::time_point m_lastUpdate{};
            std::optional<double> m_warn;
            std::optional<double> m_crit;
            bool m_visible = true;
            std::optional<double> m_warnOverride;
            std::optional<double> m_critOverride;
            bool m_alarmEnabled = true;
    };
}
