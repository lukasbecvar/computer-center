#include "sensors/sensor_manager.hpp"
#include "utils/logger.hpp"
#include <algorithm>
#include <exception>

namespace computer_center
{
    void SensorManager::addSource(SensorSource source)
    {
        const std::lock_guard<std::mutex> lock(m_sourcesMutex);
        m_sources.push_back(std::move(source));
    }

    std::size_t SensorManager::discover()
    {
        const std::lock_guard<std::mutex> sourceLock(m_sourcesMutex);
        std::vector<DiscoveredSensor> found;
        for (const auto& source : m_sources)
        {
            try
            {
                auto sensors = source();
                std::move(sensors.begin(), sensors.end(), std::back_inserter(found));
            }
            catch (const std::exception& error)
            {
                utils::logError(std::string("sensor discovery failed: ") + error.what());
            }
        }
        std::stable_sort(found.begin(), found.end(), [](const DiscoveredSensor& a, const DiscoveredSensor& b)
        {
            return a.category != b.category ? a.category < b.category : a.name < b.name;
        });
        makeNamesUnique(found);

        const std::lock_guard<std::mutex> lock(m_mutex);
        std::vector<Entry> entries;
        for (auto& item : found)
        {
            const auto sameId = [&item](const Entry& entry) { return entry.sensor->id() == item.id; };
            if (std::any_of(entries.begin(), entries.end(), sameId))
            {
                continue;
            }
            Entry entry;
            // keep the object, its minimum and maximum belong to the running session
            if (const auto known = std::find_if(m_entries.begin(), m_entries.end(), sameId); known != m_entries.end())
            {
                entry.sensor = known->sensor;
                entry.sensor->setName(item.name);
            }
            else
            {
                entry.sensor = std::make_shared<Sensor>(item.id, item.name, item.category, item.source);
                if (const auto config = m_configs.find(item.id); config != m_configs.end())
                {
                    entry.sensor->applyConfig(config->second);
                }
            }
            entry.ownLimits = item.warning.has_value() || item.critical.has_value() || item.category == SensorCategory::Fan;
            if (entry.ownLimits)
            {
                entry.sensor->setThresholds(item.warning, item.critical);
            }
            else
            {
                entry.sensor->setThresholds(m_warning, m_critical);
            }
            entry.read = std::move(item.read);
            entries.push_back(std::move(entry));
        }
        // remember the settings of sensors that disappeared
        for (const auto& entry : m_entries)
        {
            m_configs[entry.sensor->id()] = entry.sensor->config();
        }
        m_entries = std::move(entries);
        utils::logInfo("sensors: " + std::to_string(m_entries.size()) + " inputs found");
        return m_entries.size();
    }

    void SensorManager::poll()
    {
        const std::lock_guard<std::mutex> sourceLock(m_sourcesMutex);
        std::vector<Entry> entries;
        {
            const std::lock_guard<std::mutex> lock(m_mutex);
            entries = m_entries;
        }
        for (const auto& entry : entries)
        {
            std::optional<double> value;
            try
            {
                value = entry.read();
            }
            catch (const std::exception& error)
            {
                utils::logWarn("cannot read sensor " + entry.sensor->id() + ": " + error.what());
            }
            entry.sensor->update(value.value_or(0.0), value.has_value());
        }
    }

    std::vector<std::shared_ptr<Sensor>> SensorManager::all() const
    {
        const std::lock_guard<std::mutex> lock(m_mutex);
        std::vector<std::shared_ptr<Sensor>> result;
        result.reserve(m_entries.size());
        for (const auto& entry : m_entries)
        {
            result.push_back(entry.sensor);
        }
        return result;
    }

    std::shared_ptr<Sensor> SensorManager::findById(const std::string& id) const
    {
        const std::lock_guard<std::mutex> lock(m_mutex);
        for (const auto& entry : m_entries)
        {
            if (entry.sensor->id() == id)
            {
                return entry.sensor;
            }
        }
        return nullptr;
    }

    void SensorManager::resetMinMaxAll() const
    {
        for (const auto& sensor : all())
        {
            sensor->resetMinMax();
        }
    }

    void SensorManager::setConfigs(std::map<std::string, SensorConfig> configs)
    {
        const std::lock_guard<std::mutex> lock(m_mutex);
        m_configs = std::move(configs);
        for (const auto& entry : m_entries)
        {
            if (const auto it = m_configs.find(entry.sensor->id()); it != m_configs.end())
            {
                entry.sensor->applyConfig(it->second);
            }
        }
    }

    std::map<std::string, SensorConfig> SensorManager::collectConfigs() const
    {
        const std::lock_guard<std::mutex> lock(m_mutex);
        auto result = m_configs;
        for (const auto& entry : m_entries)
        {
            result[entry.sensor->id()] = entry.sensor->config();
        }
        // defaults need not be stored
        std::erase_if(result, [](const auto& item) { return item.second == SensorConfig{}; });
        return result;
    }

    void SensorManager::setDefaultThresholds(double warning, double critical)
    {
        const std::lock_guard<std::mutex> lock(m_mutex);
        m_warning = warning;
        m_critical = critical;
        for (const auto& entry : m_entries)
        {
            if (!entry.ownLimits)
            {
                entry.sensor->setThresholds(m_warning, m_critical);
            }
        }
    }
}
