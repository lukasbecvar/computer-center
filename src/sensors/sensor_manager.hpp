#pragma once

#include "sensors/sensor_source.hpp"
#include <map>
#include <memory>
#include <mutex>
#include <vector>

namespace computer_center
{
    inline constexpr double kWarningTempMinC = 40.0;
    inline constexpr double kWarningTempMaxC = 110.0;

    // discover() and poll() may run on different threads, rediscovery never duplicates a sensor
    class SensorManager
    {
        public:
            void addSource(SensorSource source);
            std::size_t discover();
            void poll();
            [[nodiscard]] std::vector<std::shared_ptr<Sensor>> all() const;
            [[nodiscard]] std::shared_ptr<Sensor> findById(const std::string& id) const;
            void resetMinMaxAll() const;
            void setConfigs(std::map<std::string, SensorConfig> configs);
            // includes the settings of sensors that are not connected right now
            [[nodiscard]] std::map<std::string, SensorConfig> collectConfigs() const;
            // limits of all sensors that do not bring their own
            void setDefaultThresholds(double warning, double critical);

        private:
            struct Entry
            {
                std::shared_ptr<Sensor> sensor;
                std::function<std::optional<double>()> read;
                bool ownLimits = false;
            };
            std::mutex m_sourcesMutex; // serialises access to the devices
            std::vector<SensorSource> m_sources;
            mutable std::mutex m_mutex; // guards the lists below
            std::vector<Entry> m_entries;
            std::map<std::string, SensorConfig> m_configs;
            double m_warning = 90.0;
            double m_critical = 95.0;
    };
}
